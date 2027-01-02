#include "Common.h"
#include "BFPlatform.h"
#include <stdlib.h>
#include <errno.h>
#include <sys/stat.h>
#ifdef BF_PLATFORM_LINUX
#include <sys/syscall.h>
#endif
#ifndef BF_PLATFORM_DARWIN
#include <sys/sysinfo.h>
#endif
#include <poll.h>
#include <wchar.h>
#include <fcntl.h>
#include <time.h>
#ifdef BFP_HAS_DLINFO
#include <link.h>
#endif
#include <dirent.h>
#include <unistd.h>
#ifndef BF_PLATFORM_WASI
// wasi-libc has no memory mapping, child processes, syslog, signals, process spawning or dynamic loading
#include <sys/mman.h>
#include <sys/wait.h>
#include <syslog.h>
#include <signal.h>
#include <spawn.h>
#include <dlfcn.h>
#endif
#include "../PlatformInterface.h"
#include "../PlatformHelper.h"
#include "../../util/CritSect.h"
#include "../../util/Dictionary.h"
#include "../../util/Hash.h"
#include "../../util/HashSet.h"
#include "../../third_party/putty/wildcard.h"
#ifdef BFP_HAS_EXECINFO
#include <execinfo.h>
#endif

#ifdef BFP_HAS_BACKTRACE

#ifdef BFP_BACKTRACE_PATH
#include BFP_BACKTRACE_PATH
#elif BFP_HAS_BACKTRACE
#include "backtrace.h"
#include "backtrace-supported.h"
#endif

#endif
#define STB_SPRINTF_DECORATE(name) BF_stbsp_##name
#include "../../third_party/stb/stb_sprintf.h"
#include <cxxabi.h>
#include <random>

#ifndef BFP_PRINTF
#define BFP_PRINTF(...) printf (__VA_ARGS__)
#define BFP_ERRPRINTF(...) fprintf (stderr, __VA_ARGS__)
#endif

//#include <cxxabi.h>
//using __cxxabiv1::__cxa_demangle;

USING_NS_BF;

struct BfpPipeInfo
{
	String mPipePath;
	int mWriteHandle;
};

struct BfpFile
{
	BfpPipeInfo* mPipeInfo;
	int mHandle;
	bool mNonBlocking;
	bool mAllowTimeout;
	bool mIsStd;

	BfpFile()
	{
		mPipeInfo = NULL;
		mHandle = -1;
		mNonBlocking = false;
		mAllowTimeout = false;
		mIsStd = false;
	}

	BfpFile(int handle)
	{
		mPipeInfo = NULL;
		mHandle = handle;
		mNonBlocking = false;
		mAllowTimeout = false;
		mIsStd = false;
	}

	~BfpFile()
	{
		delete mPipeInfo;
	}
};

class FileWatchManager;
static FileWatchManager* gFileWatchManager = NULL;
class FileWatchManager
{
public:
    virtual ~FileWatchManager() {}
    virtual bool Init() = 0;
    virtual void Shutdown() = 0;
    virtual BfpFileWatcher* WatchDirectory(const char* path, BfpDirectoryChangeFunc callback, BfpFileWatcherFlags flags, void* userData, BfpFileResult* outResult) = 0;
    virtual void Remove(BfpFileWatcher* watcher) = 0;
	static FileWatchManager* Allocate();

    static FileWatchManager* Get();
};

class NullFilewatchManager : public FileWatchManager
{
    virtual bool Init() { return false; }
    virtual void Shutdown() {}
    virtual BfpFileWatcher* WatchDirectory(const char* path, BfpDirectoryChangeFunc callback, BfpFileWatcherFlags flags, void* userData, BfpFileResult* outResult) { NOT_IMPL; return NULL; }
    virtual void Remove(BfpFileWatcher* watcher) { NOT_IMPL; }
};

#ifndef BFP_HAS_FILEWATCHER
FileWatchManager* FileWatchManager::Allocate()
{
	return new NullFilewatchManager();
}
#endif

FileWatchManager* FileWatchManager::Get()
{
    if (gFileWatchManager == NULL)
    {
        auto fileWatcher = FileWatchManager::Allocate();
    	if (auto prevValue = __sync_val_compare_and_swap(&gFileWatchManager, NULL, fileWatcher))
    	{
    		delete fileWatcher;
    		return prevValue;
    	}
        gFileWatchManager->Init();
    }
    return gFileWatchManager;
}

BfpTimeStamp BfpToTimeStamp(const timespec& ts)
{
    return (int64)(ts.tv_sec * 10000000) + (int64)(ts.tv_nsec / 100) + 116444736000000000;
}

int gBFPlatformLastError = 0;

uint32 Beefy::BFTickCount()
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        return 0;
    return (uint32)((uint64)now.tv_sec * 1000.0 + (uint64)now.tv_nsec / 1000000);
}

int64 Beefy::EndianSwap(int64 val)
{
	return __builtin_bswap64(val);
}

/*int* GetStdHandle(int32 handleId)
{
    if (handleId == STD_INPUT_HANDLE)
        return (int*)STDIN_FILENO;
    if (handleId == STD_OUTPUT_HANDLE)
        return (int*)STDOUT_FILENO;
    return (int*)STDERR_FILENO;
}*/

/*int32 GetFileType(HANDLE fileHandle)
{
    if (isatty(file->mHandleHandle))
        return FILE_TYPE_CHAR;
    return FILE_TYPE_DISK;
}*/

/*bool WriteFile(HANDLE hFile, void* lpBuffer, uint32 nNumberOfBytesToWrite, uint32* lpNumberOfBytesWritten, OVERLAPPED* lpOverlapped)
{
#ifdef BF_PLATFORM_IOS
    int logType = -1;
    if (hFile == (int*)STDOUT_FILENO)
        logType = LOG_WARNING;
    else if (hFile == (int*)STDERR_FILENO)
        logType = LOG_ERR;

    if (logType != -1)
    {
        static std::string strOut;
        strOut.resize(nNumberOfBytesToWrite);
        memcpy(&strOut[0], lpBuffer, nNumberOfBytesToWrite);
        if ((strOut[0] != '\r') && (strOut[0] != '\n'))
            syslog(LOG_WARNING, "%s", strOut.c_str());
    }
#endif

    int writeCount = (int)::write((int)(intptr)hFile, lpBuffer, nNumberOfBytesToWrite);
    if (writeCount == -1)
    {
        //TODO: set gBFPlatformLastError
        lpNumberOfBytesWritten = 0;
        return false;
    }

    *lpNumberOfBytesWritten = (uint32)writeCount;
    return true;
}*/

int64 Beefy::GetFileTimeWrite(const StringImpl& path)
{
    struct stat statbuf = {0};
    int result = stat(path.c_str(), &statbuf);
    if (result == -1)
        return 0;

    return statbuf.st_mtime;
}

/*DWORD GetTimeZoneInformation(TIME_ZONE_INFORMATION* lpTimeZoneInformation)
{
    std::wstring tzName0 = Beefy::UTF8Decode(tzname[0]);
    std::wstring tzName1 = Beefy::UTF8Decode(tzname[1]);

    bool isDST = false;

    time_t timeNow;
    time(&timeNow);
    tm tmNow = *gmtime(&timeNow);
    isDST = tmNow.tm_isdst;

    struct tm checkTM;
    memset(&checkTM, 0, sizeof(tm));
    checkTM.tm_mday = 1;
    checkTM.tm_year = tmNow.tm_year;
    time_t checkTime = mktime(&checkTM);

    time_t lastOffset = 0;
    time_t minOffset = 0;
    time_t maxOffset = 0;

    for (int pass = 0; pass < 2; pass++)
    {
        int searchDir = 60*60*24;
        int thresholdCount = 0;

        while (true)
        {
            checkTime += searchDir;

            tm checkTM = *gmtime(&checkTime);

            if (checkTM.tm_year != tmNow.tm_year)
                break; // No DST

            mktime(&checkTM);

            time_t offset = checkTM.tm_gmtoff;
            if (lastOffset != offset)
            {
                if (thresholdCount == 0)
                {
                    minOffset = offset;
                    maxOffset = offset;
                }
                else if (thresholdCount == 3)
                {
                    SYSTEMTIME* sysTimeP = (offset == minOffset) ?
                    &lpTimeZoneInformation->StandardDate :
                    &lpTimeZoneInformation->DaylightDate;

                    if (offset == minOffset)
                        tzName0 = Beefy::UTF8Decode(checkTM.tm_zone);
                    else
                        tzName1 = Beefy::UTF8Decode(checkTM.tm_zone);

                    sysTimeP->wDay = 0;
                    sysTimeP->wDayOfWeek = 0;
                    sysTimeP->wYear = checkTM.tm_year + 1900;
                    sysTimeP->wMonth = checkTM.tm_mon;
                    sysTimeP->wDay = checkTM.tm_mday + 1;
                    sysTimeP->wHour = checkTM.tm_hour;
                    sysTimeP->wMinute = checkTM.tm_min;
                    sysTimeP->wSecond = checkTM.tm_sec;
                    sysTimeP->wMilliseconds = 0;

                    break;
                }
                else
                {
                    if (thresholdCount == 1)
                        searchDir /= -24;
                    else
                        searchDir /= -60;
                    minOffset = std::min(minOffset, offset);
                    maxOffset = std::max(maxOffset, offset);
                }
                thresholdCount++;
                lastOffset = offset;
            }
        }
    }

    wcsncpy(lpTimeZoneInformation->StandardName, tzName0.c_str(), 32);
    wcsncpy(lpTimeZoneInformation->DaylightName, tzName1.c_str(), 32);

    lpTimeZoneInformation->DaylightBias = (int32)maxOffset;
    lpTimeZoneInformation->StandardBias = (int32)minOffset;

    if (minOffset == maxOffset)
        return 0;
    return isDST ? 2 : 1;
}*/

bool Beefy::FileExists(const StringImpl& path, String* outActualName)
{
    struct stat statbuf = {0};
    int result = stat(path.c_str(), &statbuf);
    if (result != 0)
        return false;
    return !S_ISDIR(statbuf.st_mode);
}

bool Beefy::DirectoryExists(const StringImpl& path, String* outActualName)
{
    struct stat statbuf = {0};
    int result = stat(path.c_str(), &statbuf);
    if (result != 0)
        return false;
    return S_ISDIR(statbuf.st_mode);
}

uint64 Beefy::BFGetTickCountMicro()
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        return 0;
    return ((uint64)now.tv_sec * 1000000.0 + (uint64)now.tv_nsec / 1000);
}

uint64 Beefy::BFGetTickCountMicroFast()
{
    return BFGetTickCountMicro();
}

/*
int64 abs(int64 val)
{
    return llabs(val);
}
*/
void mkdir(const char* path)
{
    mkdir(path, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);
}

// A signal handler walks these with no lock, so an entry is never freed, only cleared and reused. mVersion is odd while the
//  entry is changing, which lets the handler skip one it can't read consistently
struct BfpCrashInfoEntry
{
	BfpCrashInfoFunc mFunc;
	void* mUserData;
	volatile uint32 mVersion;
	BfpCrashInfoEntry* volatile mNext;

	void Set(BfpCrashInfoFunc func, void* userData)
	{
		mVersion = mVersion + 1;
		__sync_synchronize();
		mFunc = func;
		mUserData = userData;
		__sync_synchronize();
		mVersion = mVersion + 1;
	}
};

struct BfpGlobalData
{
	CritSect mSysCritSect;
	String mCrashInfo;
	BfpCrashInfoEntry* volatile mCrashInfoEntries = NULL;
};

static BfpGlobalData* gBfpGlobal;

static BfpGlobalData* BfpGetGlobalData()
{
	if (gBfpGlobal == NULL)
		gBfpGlobal = new BfpGlobalData();
	return gBfpGlobal;
}

// WASI has no child processes to reap
#ifndef BF_PLATFORM_WASI
struct BfpGlobalSpawnData
{
	static BfpGlobalSpawnData* s_gBfpGlobalSpawnData;
	static BfpGlobalSpawnData* Get()
	{
		if (s_gBfpGlobalSpawnData == NULL)
		{
			BfpGlobalSpawnData* spawnData = new BfpGlobalSpawnData();
			if (auto prevValue = __sync_val_compare_and_swap(&s_gBfpGlobalSpawnData, NULL, spawnData))
			{
				delete spawnData;
				return (BfpGlobalSpawnData*)prevValue;
			}
		}

		return s_gBfpGlobalSpawnData;
	}

	static void Shutdown()
	{
		BfpGlobalSpawnData* spawnData = __sync_lock_test_and_set(&s_gBfpGlobalSpawnData, NULL);
		if (spawnData == NULL)
			return;

		// Restore the previous signal handler if ours wasn't replaced
		struct sigaction sigact = {};
		if ((sigaction(SIGCHLD, NULL, &sigact) == 0) && (sigact.sa_sigaction == HandleSigchld))
		{
			sigaction(SIGCHLD, &spawnData->mOldSigaction, NULL);
		}

		spawnData->mRunning = false;
		write(spawnData->mPipeFd[1], "X", 1);
		close(spawnData->mPipeFd[1]);
		spawnData->mPipeFd[1] = -1;
	}

	CritSect mCritSect;
	Array<pid_t> mDetachedProcesses;

	volatile bool mRunning;
	volatile bool mThreadExited;
	pthread_t mReaperThread;
	int mPipeFd[2];
	struct sigaction mOldSigaction;

	BfpGlobalSpawnData()
	{
		mThreadExited = true;
		mRunning = false;
		mPipeFd[0] = -1;
		mPipeFd[1] = -1;
	}

	void InitAndStartThread()
	{
		if (mRunning)
			return;

		mRunning = true;

		if (pipe(mPipeFd) == -1)
			return;

		int flags = fcntl(mPipeFd[1], F_GETFL);
		fcntl(mPipeFd[1], F_SETFL, flags | O_NONBLOCK);

		struct sigaction sa = {};
		sa.sa_sigaction = HandleSigchld;
		sa.sa_flags = SA_SIGINFO | SA_RESTART | SA_NOCLDSTOP; // SA_NOCLDSTOP = Don't signal on stop/resume
		sigemptyset(&sa.sa_mask);
		if (sigaction(SIGCHLD, &sa, &mOldSigaction) == -1)
			return;

		if (pthread_create(&mReaperThread, NULL, &SpawnReaperThreadProc, this) != 0)
		{
			sigaction(SIGCHLD, &mOldSigaction, NULL);
			close(mPipeFd[0]);
			mPipeFd[0] = -1;
		}
	}

	void AddDetachedProcess(pid_t pid)
	{
		AutoCrit autoCrit(mCritSect);
		InitAndStartThread();
		mDetachedProcesses.Add(pid);
	}

	static void HandleSigchld(int sig, siginfo_t *info, void *ucontext)
	{
		int saved_errno = errno;
		BfpGlobalSpawnData* spawnData = BfpGlobalSpawnData::Get();
		write(spawnData->mPipeFd[1], "W", 1);
		errno = saved_errno;

		if (spawnData->mOldSigaction.sa_handler != SIG_IGN && spawnData->mOldSigaction.sa_handler != SIG_DFL)
		{
			if ((spawnData->mOldSigaction.sa_flags & SA_SIGINFO) != 0)
				spawnData->mOldSigaction.sa_sigaction(sig, info, ucontext);
			else
				spawnData->mOldSigaction.sa_handler(sig);
		}
	}

	static void* SpawnReaperThreadProc(void* pUserdata)
	{
		BfpGlobalSpawnData* spawnData = (BfpGlobalSpawnData*)pUserdata;

		Array<pid_t> detachedProcesses;
		char buffer[16];
		while (spawnData->mRunning)
		{
			ssize_t n = read(spawnData->mPipeFd[0], buffer, sizeof(buffer));
			if (n <= 0)
			{
				break;
			}

			// Copy the global list to local variable
			do
			{
				AutoCrit critSect(spawnData->mCritSect);
				if (spawnData->mDetachedProcesses.size() > 0)
				{
					detachedProcesses.Reserve(detachedProcesses.size() + spawnData->mDetachedProcesses.size());
					for (pid_t pid : spawnData->mDetachedProcesses)
						detachedProcesses.Add(pid);
					spawnData->mDetachedProcesses.Clear();
				}
			}
			while (false);

			intptr i = 0;
			while ((spawnData->mRunning) && (i < detachedProcesses.size()))
			{
				pid_t pid = detachedProcesses[i];
				int status;
				pid_t res = waitpid(pid, &status, WNOHANG);
				if (res > 0)
				{
					detachedProcesses.RemoveAtFast(i);
					continue;
				}

				i++;
			}
		}

		close(spawnData->mPipeFd[0]);
		spawnData->mPipeFd[0] = -1;

		return NULL;
	}
};

BfpGlobalSpawnData* BfpGlobalSpawnData::s_gBfpGlobalSpawnData = NULL;
#endif


#ifdef BFP_HAS_BACKTRACE

struct bt_ctx {
    struct backtrace_state *state;
    int error;
};

static void error_callback(void *data, const char *msg, int errnum)
{
    struct bt_ctx *ctx = (bt_ctx*)data;
    BFP_ERRPRINTF("ERROR: %s (%d)", msg, errnum);
    ctx->error = 1;
}

static void syminfo_callback (void *data, uintptr_t pc, const char *symname, uintptr_t symval, uintptr_t symsize)
{
    char str[4096];
    if (symname)
        BF_stbsp_snprintf(str, 4096, "%@ %s\n", pc, symname);
    else
        BF_stbsp_snprintf(str, 4096, "%@\n", pc);
    BFP_ERRPRINTF("%s", str);
}

static int full_callback(void *data, uintptr_t pc, const char* filename, int lineno, const char* function)
{
    struct bt_ctx *ctx = (bt_ctx*)data;
    if (function)
    {
        int status = -1;
        char* demangledName = abi::__cxa_demangle(function, NULL, NULL, &status );
        const char* showName = (demangledName != NULL) ? demangledName : function;

        char str[4096];
        BF_stbsp_snprintf(str, 4096, "%@ %s %s:%d\n", pc, showName, filename?filename:"??", lineno);
        BFP_ERRPRINTF("%s", str);

        if (demangledName != NULL)
            free(demangledName);
    }
    else
        backtrace_syminfo (ctx->state, pc, syminfo_callback, error_callback, data);
    return 0;
}

static int simple_callback(void *data, uintptr_t pc)
{
    struct bt_ctx *ctx = (bt_ctx*)data;
    backtrace_pcinfo(ctx->state, pc, full_callback, error_callback, data);
    return 0;
}

static inline void bt(struct backtrace_state *state)
{
    struct bt_ctx ctx = {state, 0};
    //backtrace_print(state, 0, stdout);
    backtrace_simple(state, 2, simple_callback, error_callback, &ctx);
}

#endif

static String gCmdLine;
static String gExePath;

// Whether the crash info funcs left a line unfinished
static bool gCrashInfoLineOpen;

// Signal-safe as long as 'write' and the funcs are
static void RunCrashInfoFuncs(BfpCrashWriteFunc write)
{
	if (gBfpGlobal == NULL)
		return;

	for (BfpCrashInfoEntry* entry = gBfpGlobal->mCrashInfoEntries; entry != NULL; entry = entry->mNext)
	{
		uint32 version = entry->mVersion;
		__sync_synchronize();
		BfpCrashInfoFunc func = entry->mFunc;
		void* userData = entry->mUserData;
		__sync_synchronize();
		if ((func == NULL) || ((version & 1) != 0) || (version != entry->mVersion))
			continue;

		func(write, userData);
		// The next func starts on its own line
		if (gCrashInfoLineOpen)
			write("\n", 1);
	}
}

// The fatal error report being built, while its crash info funcs run
static String* gCrashReportStr;

static void CrashWriteToReport(const char* str, int len)
{
	if ((gCrashReportStr == NULL) || (len <= 0))
		return;
	gCrashReportStr->Append(str, len);
	gCrashInfoLineOpen = str[len - 1] != '\n';
}

// Adds the crash info, and what the crash info funcs write, to a fatal error report. Expects mSysCritSect to be held
static void AddCrashInfoToReport(String& report)
{
	int startLength = (int)report.length();
	report += BfpGetGlobalData()->mCrashInfo;

	gCrashReportStr = &report;
	RunCrashInfoFuncs(CrashWriteToReport);
	gCrashReportStr = NULL;

	if ((int)report.length() != startLength)
		report += "\n";
}

#ifdef BF_PLATFORM_WASI

// WASI has no signals or in-module stack walking: a fatal error prints the crash info and traps
static void Crashed()
{
	{
		AutoCrit autoCrit(BfpGetGlobalData()->mSysCritSect);

		String debugDump;
		debugDump += "**** FATAL APPLICATION ERROR ****\n";

		AddCrashInfoToReport(debugDump);

		BFP_ERRPRINTF("%s", debugDump.c_str());
		fflush(stderr);
	}

	abort();
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_Init(int version, BfpSystemInitFlags flags)
{
	BfpGetGlobalData();

	if (version != BFP_VERSION)
	{
		BfpSystem_FatalError(StrFormat("Bfp build version '%d' does not match requested version '%d'", BFP_VERSION, version).c_str(), "BFP FATAL ERROR");
	}
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_InitCrashCatcher(BfpSystemInitFlags flags)
{
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_ShutdownCrashCatcher()
{
}

#else

typedef struct _Unwind_Context _Unwind_Context;   // opaque

typedef enum {
  _URC_NO_REASON = 0,
  _URC_OK = 0,
  _URC_FOREIGN_EXCEPTION_CAUGHT = 1,
  _URC_FATAL_PHASE2_ERROR = 2,
  _URC_FATAL_PHASE1_ERROR = 3,
  _URC_NORMAL_STOP = 4,
  _URC_END_OF_STACK = 5,
  _URC_HANDLER_FOUND = 6,
  _URC_INSTALL_CONTEXT = 7,
  _URC_CONTINUE_UNWIND = 8,
  _URC_FAILURE = 9
} _Unwind_Reason_Code;

typedef _Unwind_Reason_Code (*_Unwind_Trace_Fn)(struct _Unwind_Context *, void *);
extern "C" _Unwind_Reason_Code _Unwind_Backtrace(_Unwind_Trace_Fn, void *);
extern "C" uintptr_t _Unwind_GetIP(struct _Unwind_Context *context);

// Output for the crash report. A signal can arrive while the crashed thread holds the allocator's or
//  stdio's lock, so the signal path formats into stack buffers and uses write() instead of malloc and printf
static void SafeWrite(const char* str, intptr len)
{
    while (len > 0)
    {
        ssize_t written = write(STDERR_FILENO, str, len);
        if (written < 0)
        {
            if (errno == EINTR)
                continue;
            return;
        }
        str += written;
        len -= written;
    }
}

static void SafeWrite(const char* str)
{
    SafeWrite(str, strlen(str));
}

static void CrashWriteToStderr(const char* str, int len)
{
    if (len <= 0)
        return;
    SafeWrite(str, len);
    gCrashInfoLineOpen = str[len - 1] != '\n';
}

static void SafeWriteHex(uintptr val)
{
    char buf[2 + sizeof(uintptr) * 2];
    int pos = (int)sizeof(buf);
    do
    {
        buf[--pos] = "0123456789abcdef"[val & 0xF];
        val >>= 4;
    }
    while (val != 0);
    buf[--pos] = 'x';
    buf[--pos] = '0';
    SafeWrite(buf + pos, sizeof(buf) - pos);
}

static void SafeWriteInt(int val)
{
    char buf[16];
    int pos = (int)sizeof(buf);
    bool isNeg = val < 0;
    uint32 uval = isNeg ? (uint32)-(int64)val : (uint32)val;
    do
    {
        buf[--pos] = '0' + (uval % 10);
        uval /= 10;
    }
    while (uval != 0);
    if (isNeg)
        buf[--pos] = '-';
    SafeWrite(buf + pos, sizeof(buf) - pos);
}

struct UnwindState
{
    int mSkipCount;
    int mIdx;
    bool mCollectForAtos;
};

static String gUnwindExecStr;

static _Unwind_Reason_Code UnwindHandler(struct _Unwind_Context* context, void* ref)
{
    UnwindState* state = (UnwindState*)ref;
    state->mIdx++;
    if (state->mIdx <= state->mSkipCount)
        return _URC_NO_REASON;

    void* addr = (void*)_Unwind_GetIP(context);

    if (state->mCollectForAtos)
    {
        gUnwindExecStr += StrFormat(" %p", addr);
        return _URC_NO_REASON;
    }

    SafeWriteHex((uintptr)addr);
    Dl_info info;
    if (dladdr(addr, &info))
    {
        if (info.dli_sname)
        {
            SafeWrite(" ");
            SafeWrite(info.dli_sname);
        }
        else if (info.dli_fname)
        {
            SafeWrite(" ");
            SafeWrite(info.dli_fname);
        }
    }
    SafeWrite("\n");
    return _URC_NO_REASON;
}

// Prints each frame's address and nearest exported symbol. Safe to call from a signal handler
// noinline keeps skipCount's frame count stable
static __attribute__((noinline)) void SafeBacktrace(int skipCount)
{
    UnwindState state = { skipCount, 0, false };
    _Unwind_Backtrace(&UnwindHandler, &state);
}

static __attribute__((noinline)) bool FancyBacktrace(int skipCount)
{
#if BFP_HAS_ATOS
    gUnwindExecStr += StrFormat("atos -p %d", getpid());
    UnwindState state = { skipCount, 0, true };
    _Unwind_Backtrace(&UnwindHandler, &state);
    return system(gUnwindExecStr.c_str()) == 0;
#else
    SafeBacktrace(skipCount + 1);
    return true;
#endif
}

static void CrashReport()
{
    //
    {
        AutoCrit autoCrit(BfpGetGlobalData()->mSysCritSect);

        String debugDump;

        debugDump += "**** FATAL APPLICATION ERROR ****\n";

        AddCrashInfoToReport(debugDump);

        BFP_ERRPRINTF("%s", debugDump.c_str());
    }

#if !BFP_HAS_ATOS
    // A Beef executable exports few symbols, so most frames come out as an address in it; its
    // debug info names them.
    BFP_ERRPRINTF("Backtrace (resolve with addr2line -f -C -e <binary> <address>):\n");
#endif

    if (!FancyBacktrace(1))
    {
#ifdef BFP_HAS_EXECINFO
        void* array[64];
        size_t size;
        char** strings;
        size_t i;

        size = backtrace(array, 64);
        strings = backtrace_symbols(array, size);

        for (i = 0; i < size; i++)
            BFP_ERRPRINTF("%s\n", strings[i]);

        free(strings);
#endif
    }
}

static void Crashed()
{
    CrashReport();
    exit(1);
}

// The signals the crash catcher reports. Each is installed only where nothing else handles it
// already, so a sanitizer's or a debugger's own handler keeps the signal.
// SIGTRAP is a Debug.Break() with no debugger attached (the runtime's own error breaks only happen
// under a debugger). gdb and LLDB don't pass SIGTRAP on to the program by default, so breaks while
// debugging still stop in the debugger.
static const int gCrashSignals[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP };
static bool gCrashSignalInstalled[sizeof(gCrashSignals) / sizeof(gCrashSignals[0])];

// Set while a crash handler is installed, so threads we create give themselves a signal stack
static bool gWantAltSignalStacks;

static const char* GetSignalName(int sig)
{
    switch (sig)
    {
    case SIGFPE:
        return "SIGFPE";
    case SIGSEGV:
        return "SIGSEGV";
    case SIGBUS:
        return "SIGBUS";
    case SIGABRT:
        return "SIGABRT";
    case SIGILL:
        return "SIGILL";
    case SIGTRAP:
        return "SIGTRAP";
    }
    return NULL;
}

// Everything here must be async-signal-safe: no malloc, no stdio, no locks the crashed thread may hold
static void SigHandler(int sig)
{
    // dladdr and the unwinder take the loader's lock, which the crashed thread may hold. If that hangs us,
    //  the alarm still ends the process (with SIGALRM rather than the original signal)
    struct sigaction alarmAction;
    memset(&alarmAction, 0, sizeof(alarmAction));
    alarmAction.sa_handler = SIG_DFL;
    sigaction(SIGALRM, &alarmAction, NULL);
    alarm(10);

    SafeWrite("**** FATAL APPLICATION ERROR ****\n");

    // Crash info added before the crash is already formatted
    auto globalData = gBfpGlobal;
    if ((globalData != NULL) && (!globalData->mCrashInfo.IsEmpty()))
        SafeWrite(globalData->mCrashInfo.GetPtr(), globalData->mCrashInfo.length());

    SafeWrite("Signal: ");
    const char* sigName = GetSignalName(sig);
    if (sigName != NULL)
        SafeWrite(sigName);
    else
        SafeWriteInt(sig);
    SafeWrite("\n\n");

#if !BFP_HAS_ATOS
    // A Beef executable exports few symbols, so most frames come out as an address in it; its
    // debug info names them.
    SafeWrite("Backtrace (resolve with addr2line -f -C -e <binary> <address>):\n");
#endif
    // Skip SafeBacktrace and this handler
    SafeBacktrace(2);

    // These run the program's code in a crashed process, so they come last: if one crashes too, the process ends here
    //  with the rest of the report already written
    SafeWrite("\n");
    RunCrashInfoFuncs(CrashWriteToStderr);

    // SA_RESETHAND put the default action back, so raising the signal again ends the process
    // the way it would have ended without us: the same exit status, and a core dump if enabled.
    raise(sig);
}

static void* gMainAltSignalStack;

// mmaps a signal stack with a guard page below it, so an overflow inside the handler itself faults
//  instead of running into other memory
static void* CreateAltSignalStack(size_t& outSize)
{
    size_t pageSize = (size_t)sysconf(_SC_PAGESIZE);
    size_t size = 64 * 1024;
#ifdef _SC_SIGSTKSZ
    // Since glibc 2.34 SIGSTKSZ is no longer a constant; large-register CPUs (AVX-512, AMX) need more
    long minSize = sysconf(_SC_SIGSTKSZ);
    if ((minSize > 0) && ((size_t)minSize > size))
        size = (size_t)minSize;
#endif
    size = (size + pageSize - 1) & ~(pageSize - 1);

    void* mem = mmap(NULL, size + pageSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED)
        return NULL;
    mprotect(mem, pageSize, PROT_NONE);
    outSize = size;
    return mem;
}

static void DeleteAltSignalStack(void* mem, size_t size)
{
    munmap(mem, size + (size_t)sysconf(_SC_PAGESIZE));
}

// Gives the current thread a signal stack unless it already has one (Android's libc gives every thread one,
//  and a host process may have set its own). Returns the mapping when we created one
static void* InstallAltSignalStack(size_t& outSize)
{
    stack_t current;
    if ((sigaltstack(NULL, &current) == 0) && ((current.ss_flags & SS_DISABLE) == 0))
        return NULL;

    size_t size = 0;
    void* mem = CreateAltSignalStack(size);
    if (mem == NULL)
        return NULL;

    stack_t stack = {};
    stack.ss_sp = (uint8*)mem + sysconf(_SC_PAGESIZE);
    stack.ss_size = size;
    if (sigaltstack(&stack, NULL) != 0)
    {
        DeleteAltSignalStack(mem, size);
        return NULL;
    }
    outSize = size;
    return mem;
}

// A signal stack for the lifetime of a thread we create. sigaltstack is per-thread and pthread_create
//  clears it, so each thread has to install its own
struct ThreadAltSignalStack
{
    void* mMem;
    size_t mSize;

    ThreadAltSignalStack()
    {
        mMem = NULL;
        mSize = 0;
        if (gWantAltSignalStacks)
            mMem = InstallAltSignalStack(mSize);
    }

    ~ThreadAltSignalStack()
    {
        if (mMem == NULL)
            return;
        stack_t stack = {};
        stack.ss_flags = SS_DISABLE;
        sigaltstack(&stack, NULL);
        DeleteAltSignalStack(mMem, mSize);
    }
};

BFP_EXPORT void BFP_CALLTYPE BfpSystem_Init(int version, BfpSystemInitFlags flags)
{
	BfpGetGlobalData();

    if (version != BFP_VERSION)
    {
        BfpSystem_FatalError(StrFormat("Bfp build version '%d' does not match requested version '%d'", BFP_VERSION, version).c_str(), "BFP FATAL ERROR");
    }

    // By field name: the members' order differs between C libraries (bionic puts sa_flags
    // first), so a positional initializer is not portable.
    struct sigaction ignoreAction;
    memset(&ignoreAction, 0, sizeof(ignoreAction));
    ignoreAction.sa_handler = SIG_IGN;
    sigaction(SIGPIPE, &ignoreAction, NULL);

}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_InitCrashCatcher(BfpSystemInitFlags flags)
{
    // A silent crash reports nothing: the default actions stand.
    if ((flags & BfpSystemInitFlag_SilentCrash) != 0)
        return;

    // Its own stack, so a stack overflow can still be reported: the overflowing thread's stack
    // has no room left for the handler. This covers the initializing thread; threads created
    // through BfpThread_Create install their own (ThreadAltSignalStack).
    if (gMainAltSignalStack == NULL)
    {
        size_t size = 0;
        gMainAltSignalStack = InstallAltSignalStack(size);
    }

    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = SigHandler;
    sigemptyset(&action.sa_mask);
    // SA_RESETHAND: a crash inside the handler itself takes the default action.
    // SA_ONSTACK: the kernel ignores it on a thread with no signal stack, which then uses its own stack.
    action.sa_flags = SA_RESETHAND | SA_ONSTACK;

    for (int i = 0; i < (int)(sizeof(gCrashSignals) / sizeof(gCrashSignals[0])); i++)
    {
        struct sigaction current;
        if ((sigaction(gCrashSignals[i], NULL, &current) != 0) || (current.sa_handler != SIG_DFL))
            continue;
        gCrashSignalInstalled[i] = sigaction(gCrashSignals[i], &action, NULL) == 0;
        if (gCrashSignalInstalled[i])
            gWantAltSignalStacks = true;
    }
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_ShutdownCrashCatcher()
{
    for (int i = 0; i < (int)(sizeof(gCrashSignals) / sizeof(gCrashSignals[0])); i++)
    {
        if (!gCrashSignalInstalled[i])
            continue;
        gCrashSignalInstalled[i] = false;

        // Only put back the default where our handler is still the one installed; code that set
        // its own handler after us keeps it
        struct sigaction current;
        if ((sigaction(gCrashSignals[i], NULL, &current) == 0) && (current.sa_handler == SigHandler))
            signal(gCrashSignals[i], SIG_DFL);
    }
    gWantAltSignalStacks = false;
}

#endif // BF_PLATFORM_WASI

BFP_EXPORT void BFP_CALLTYPE BfpSystem_SetCommandLine(int argc, char** argv)
{
#ifdef BF_PLATFORM_DARWIN
    char path[4096];
    uint32_t size = sizeof(path);
    if (_NSGetExecutablePath(path, &size) == 0)
        gExePath = path;

    // When when running with a './file', we end up with an annoying '/./' in our path
    gExePath.Replace("/./", "/");
#else
    char exePath[PATH_MAX] = { 0 };
    int nchar = readlink("/proc/self/exe", exePath, PATH_MAX);
    if (nchar > 0)
    {
        gExePath = exePath;
    }
#endif

    if (gExePath.IsEmpty())
    {
        char* relPath = argv[0];
        char* cwd = getcwd(NULL, 0);
        gExePath = GetAbsPath(relPath, cwd);
        free(cwd);
    }

	for (int i = 0; i < argc; i++)
	{
		if (i != 0)
			gCmdLine.Append(' ');

		String arg = argv[i];
		if (arg.IsEmpty() || arg.Contains(' ') || arg.Contains('\t') || arg.Contains('\r') || arg.Contains('\n') || arg.Contains('\"'))
		{
			arg.Replace("\"", "\\\"");
			gCmdLine.Append("\"");
			gCmdLine.Append(arg);
			gCmdLine.Append("\"");
		}
		else
			gCmdLine.Append(arg);
	}
}


BFP_EXPORT void BFP_CALLTYPE BfpSystem_SetCrashReportKind(BfpCrashReportKind crashReportKind)
{

}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_AddCrashInfoFunc(BfpCrashInfoFunc crashInfoFunc, void* userData)
{
	auto globalData = BfpGetGlobalData();
	AutoCrit autoCrit(globalData->mSysCritSect);

	BfpCrashInfoEntry* lastEntry = NULL;
	for (BfpCrashInfoEntry* entry = globalData->mCrashInfoEntries; entry != NULL; entry = entry->mNext)
	{
		if (entry->mFunc == NULL)
		{
			entry->Set(crashInfoFunc, userData);
			return;
		}
		lastEntry = entry;
	}

	BfpCrashInfoEntry* newEntry = new BfpCrashInfoEntry();
	newEntry->Set(crashInfoFunc, userData);
	// Filled in before a signal handler can find it
	__sync_synchronize();
	if (lastEntry != NULL)
		lastEntry->mNext = newEntry;
	else
		globalData->mCrashInfoEntries = newEntry;
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_RemoveCrashInfoFunc(BfpCrashInfoFunc crashInfoFunc, void* userData)
{
	auto globalData = BfpGetGlobalData();
	AutoCrit autoCrit(globalData->mSysCritSect);
	for (BfpCrashInfoEntry* entry = globalData->mCrashInfoEntries; entry != NULL; entry = entry->mNext)
	{
		if ((entry->mFunc == crashInfoFunc) && (entry->mUserData == userData))
		{
			entry->Set(NULL, NULL);
			return;
		}
	}
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_AddCrashInfo(const char* str)
{
    AutoCrit autoCrit(BfpGetGlobalData()->mSysCritSect);
	auto& crashInfo = BfpGetGlobalData()->mCrashInfo;
	crashInfo.Append(str);
	// One entry per line, as on Windows
	if ((!crashInfo.IsEmpty()) && (!crashInfo.EndsWith('\n')))
		crashInfo.Append('\n');
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_SetCrashRelaunchCmd(const char* str)
{
}

void BfpSystem_Shutdown()
{
    if (gFileWatchManager != NULL)
    {
        gFileWatchManager->Shutdown();
        gFileWatchManager = NULL;
    }

#ifndef BF_PLATFORM_WASI
	BfpGlobalSpawnData::Shutdown();
#endif
}

BFP_EXPORT uint32 BFP_CALLTYPE BfpSystem_TickCount()
{
    return Beefy::BFTickCount();
}

BFP_EXPORT BfpTimeStamp BFP_CALLTYPE BfpSystem_GetTimeStamp()
{
	struct timeval tv;
	BfpTimeStamp result = 11644473600LL;
	gettimeofday(&tv, NULL);
	result += tv.tv_sec;
	result *= 10000000LL;
	result += tv.tv_usec * 10;
	return result;
}

BFP_EXPORT uint16 BFP_CALLTYPE BfpSystem_EndianSwap16(uint16 val)
{
    return __builtin_bswap16(val);
}

BFP_EXPORT uint32 BFP_CALLTYPE BfpSystem_EndianSwap32(uint32 val)
{
    return __builtin_bswap32(val);
}

BFP_EXPORT uint64 BFP_CALLTYPE BfpSystem_EndianSwap64(uint64 val)
{
    return __builtin_bswap64(val);
}

BFP_EXPORT uint32 BFP_CALLTYPE BfpSystem_InterlockedExchange32(uint32* ptr, uint32 val)
{
	// __sync_lock_test_and_set only has Acquire semantics, so we need a __sync_synchronize to enforce a full barrier
	uint32 prevVal = __sync_lock_test_and_set(ptr, val);
	__sync_synchronize();
	return prevVal;
}

BFP_EXPORT uint64 BFP_CALLTYPE BfpSystem_InterlockedExchange64(uint64* ptr, uint64 val)
{
	// __sync_lock_test_and_set only has Acquire semantics, so we need a __sync_synchronize to enforce a full barrier
	uint64 prevVal = __sync_lock_test_and_set(ptr, val);
	__sync_synchronize();
	return prevVal;
}

BFP_EXPORT uint32 BFP_CALLTYPE BfpSystem_InterlockedExchangeAdd32(uint32* ptr, uint32 val)
{
	return __sync_fetch_and_add(ptr, val);
}

BFP_EXPORT uint64 BFP_CALLTYPE BfpSystem_InterlockedExchangeAdd64(uint64* ptr, uint64 val)
{
	return __sync_fetch_and_add(ptr, val);
}

BFP_EXPORT uint32 BFP_CALLTYPE BfpSystem_InterlockedCompareExchange32(uint32* ptr, uint32 oldVal, uint32 newVal)
{
    return __sync_val_compare_and_swap(ptr, oldVal, newVal);
}

BFP_EXPORT uint64 BFP_CALLTYPE BfpSystem_InterlockedCompareExchange64(uint64* ptr, uint64 oldVal, uint64 newVal)
{
    return __sync_val_compare_and_swap(ptr, oldVal, newVal);
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_FatalError(const char* error, const char* title)
{
    BFP_ERRPRINTF("%s\n", error);
    fflush(stderr);
    Crashed();
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_GetCommandLine(char* outStr, int* inOutStrSize, BfpSystemResult* outResult)
{
    TryStringOut(gCmdLine, outStr, inOutStrSize, (BfpResult*)outResult);
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_GetExecutablePath(char* outStr, int* inOutStrSize, BfpSystemResult* outResult)
{
	TryStringOut(gExePath, outStr, inOutStrSize, (BfpResult*)outResult);
}

extern char **environ;

BFP_EXPORT void BFP_CALLTYPE BfpSystem_GetEnvironmentStrings(char* outStr, int* inOutStrSize, BfpSystemResult* outResult)
{
    String env;

    char** envPtr = environ;
    while (true)
    {
        char* envStr = *envPtr;
        if (envStr == NULL)
            break;

        env.Append(envStr, strlen(envStr) + 1);
        ++envPtr;
    }

    TryStringOut(env, outStr, inOutStrSize, (BfpResult*)outResult);
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_GetEnvironmentVariable(const char* var, char* outStr, int* inOutStrSize, BfpSystemResult* outResult)
{
    char* value = getenv(var);
    if (!value)
    {
        OUTRESULT((BfpSystemResult)(int)BfpResult_UnknownError);
        return;
    }
    TryStringOut(String(value), outStr, inOutStrSize, (BfpResult*)outResult);
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_SetEnvironmentVariable(const char* var, const char* value, BfpSystemResult* outResult)
{
    if (setenv(var, value, 1/* override exisiting entry */))
        OUTRESULT((BfpSystemResult)(int)BfpResult_UnknownError);
    else
        OUTRESULT(BfpSystemResult_Ok);
}

BFP_EXPORT int BFP_CALLTYPE BfpSystem_GetNumLogicalCPUs(BfpSystemResult* outResult)
{
#ifdef BF_PLATFORM_ANDROID
    // The cores online now: bionic has sysconf, not glibc's get_nprocs_conf.
    OUTRESULT(BfpSystemResult_Ok);
    long count = sysconf(_SC_NPROCESSORS_ONLN);
    return (count > 0) ? (int)count : 1;
#elif defined BF_PLATFORM_DARWIN
    OUTRESULT(BfpSystemResult_Ok);
    int count = 1;
    size_t count_len = sizeof(count);
    sysctlbyname("hw.logicalcpu", &count, &count_len, NULL, 0);
    return count;
#else
    OUTRESULT(BfpSystemResult_Ok);
    return get_nprocs_conf();
#endif
}

BFP_EXPORT int64 BFP_CALLTYPE BfpSystem_GetCPUTick()
{
	return 10000000;
}

BFP_EXPORT int64 BFP_CALLTYPE BfpSystem_GetCPUTickFreq()
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (now.tv_sec * 10000000LL) + now.tv_nsec / 100;
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_CreateGUID(BfpGUID* outGuid)
{
// 	uuid_t guid;
// 	uuid_generate(guid);
// 	BfpGUID bfpGuid;
// 	memcpy(&bfpGuid, guid, 16);
// 	return bfpGuid;

	uint8* ptr = (uint8*)outGuid;

#ifdef BF_PLATFORM_WASI
	// The host's random_get, without pulling in libc++'s random_device
	getentropy(ptr, 16);
#else
	std::random_device rd;
	std::mt19937 gen(rd());
	std::uniform_int_distribution<uint8> dis(0, 255);
	for (int i = 0; i < 16; i++)
		ptr[i] = dis(gen);
#endif

	// variant must be 10xxxxxx
	ptr[8] &= 0xBF;
	ptr[8] |= 0x80;

	// version must be 0100xxxx
	ptr[6] &= 0x4F;
	ptr[6] |= 0x40;
}

BFP_EXPORT void BFP_CALLTYPE BfpSystem_GetComputerName(char* outStr, int* inOutStrSize, BfpSystemResult* outResult)
{
	char hostName[1024];
	gethostname(hostName, 1024);
	TryStringOut(hostName, outStr, inOutStrSize, (BfpResult*)outResult);
}

// WasiCommon.cpp implements this section for WASI
#ifndef BF_PLATFORM_WASI

// BfpProcess

struct BfpProcess
{
    pid_t mProcessId;
    String mImageName;

    BfpProcess()
    {
        mProcessId = -1;
    }
};

BFP_EXPORT intptr BFP_CALLTYPE BfpProcess_GetCurrentId()
{
    return getpid();
}

BFP_EXPORT bool BFP_CALLTYPE BfpProcess_IsRemoteMachine(const char* machineName)
{
    return false;
}

BFP_EXPORT BfpProcess* BFP_CALLTYPE BfpProcess_GetById(const char* machineName, int processId, BfpProcessResult* outResult)
{
#ifdef BF_PLATFORM_LINUX
    pid_t pid = static_cast<pid_t>(processId);

    char proc_dir[64];
    snprintf(proc_dir, sizeof(proc_dir), "/proc/%d", pid);

    if (access(proc_dir, F_OK) != 0)
    {
        OUTRESULT(BfpProcessResult_NotFound);
        return NULL;
    }

    BfpProcess* process = new BfpProcess();
    process->mProcessId = pid;
    return process;
#else
    NOT_IMPL;
    return NULL;
#endif
}

BFP_EXPORT void BFP_CALLTYPE BfpProcess_Enumerate(const char* machineName, BfpProcess** outProcesses, int* inOutProcessesSize, BfpProcessResult* outResult)
{
#ifdef BF_PLATFORM_LINUX
    DIR* procDir = opendir("/proc");
    if (!procDir)
    {
        *inOutProcessesSize = 0;
        return;
    }

    Beefy::Array<BfpProcess*> processList;
    struct dirent* entry;
    while ((entry = readdir(procDir)) != NULL)
    {
        const char* name = entry->d_name;
        bool is_pid = name[0] != '\0';
        for (const char* p = name; *p; ++p)
        {
            if (*p < '0' || *p > '9')
            {
                is_pid = false;
                break;
            }
        }

        if (is_pid)
        {
            pid_t pid = static_cast<pid_t>(atoi(name));
            if (pid == 0)
                continue;

            BfpProcess* proc = new BfpProcess();
            proc->mProcessId = pid;
            processList.Add(proc);
        }
    }

    closedir(procDir);

    if (static_cast<int>(processList.size()) > *inOutProcessesSize)
    {
        *inOutProcessesSize = static_cast<int>(processList.size());
        OUTRESULT(BfpProcessResult_InsufficientBuffer);
        for (BfpProcess* p_del : processList)
            delete p_del;
        return;
    }

    for (size_t i = 0; i < processList.size(); ++i)
        outProcesses[i] = processList[i];
    *inOutProcessesSize = static_cast<int>(processList.size());
	OUTRESULT(BfpProcessResult_Ok);
#else
    NOT_IMPL;
#endif
}

BFP_EXPORT void BFP_CALLTYPE BfpProcess_Release(BfpProcess* process)
{
    delete process;
}

BFP_EXPORT bool BFP_CALLTYPE BfpProcess_WaitFor(BfpProcess* process, int waitMS, int* outExitCode, BfpProcessResult* outResult)
{
#if defined(BF_PLATFORM_LINUX) && defined(SYS_pidfd_open)
	const int processFd = syscall(SYS_pidfd_open, process->mProcessId, 0);
	if (processFd < 0)
	{
		if (errno == ESRCH)
		{
			OUTRESULT(BfpProcessResult_NotFound);
			return true;
		}

		OUTRESULT(BfpProcessResult_UnknownError);
		return false;
	}
	defer( close(processFd) );

	pollfd pfd = { processFd, POLLIN, 0};
	if (poll(&pfd, 1, waitMS) == -1)
	{
		OUTRESULT(BfpProcessResult_UnknownError);
		return false;
	}

	if ((pfd.revents & POLLIN) == POLLIN)
	{
		// No reliable way to check for exit code
		if (outExitCode != NULL)
			*outExitCode = 0;
		return true;
	}

	OUTRESULT(BfpProcessResult_Ok);
	return false;

#else
	NOT_IMPL;
	return false;
#endif
}

BFP_EXPORT void BFP_CALLTYPE BfpProcess_GetMainWindowTitle(BfpProcess* process, char* outTitle, int* inOutTitleSize, BfpProcessResult* outResult)
{
    String title;
    TryStringOut(title, outTitle, inOutTitleSize, (BfpResult*)outResult);
}

BFP_EXPORT void BFP_CALLTYPE BfpProcess_GetProcessName(BfpProcess* process, char* outName, int* inOutNameSize, BfpProcessResult* outResult)
{
    if (process->mImageName.IsEmpty())
    {
#ifdef BF_PLATFORM_LINUX
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "/proc/%d/exe", process->mProcessId);
        char name_buf[PATH_MAX] = {0};
        ssize_t len = readlink(path, name_buf, sizeof(name_buf) - 1);
        if (len != -1)
        {
            name_buf[len] = '\0';
            process->mImageName.Append(GetFileName(name_buf));
        }
        else
        {
            // Only 15 characters of the process name are returned by this, but it works for all processes.
            snprintf(path, sizeof(path), "/proc/%d/comm", process->mProcessId);
            FILE* fp = fopen(path, "r");
            if (fp)
            {
                if (fgets(name_buf, sizeof(name_buf), fp)) {
                    size_t len = strcspn(name_buf, "\n");
                    name_buf[len] = '\0';
                    process->mImageName.Append(name_buf, len);
                }
                fclose(fp);
            }
        }
#else
        NOT_IMPL;
#endif
    }
    TryStringOut(process->mImageName, outName, inOutNameSize, (BfpResult*)outResult);
}

BFP_EXPORT int BFP_CALLTYPE BfpProcess_GetProcessId(BfpProcess* process)
{
    return process->mProcessId;
}

// BfpSpawn

struct BfpSpawn
{
    int mPid;
    bool mExited;
    int mStatus;
    int mStdInFD;
    int mStdOutFD;
    int mStdErrFD;
};

/// Creates a pipe whose ends are not inherited by other concurrently spawned processes
static bool BfpSpawn_CreatePipe(int fds[2])
{
#if defined(BF_PLATFORM_LINUX) || defined(BF_PLATFORM_ANDROID)
	return pipe2(fds, O_CLOEXEC) == 0;
#else
	if (pipe(fds) != 0)
		return false;
	fcntl(fds[0], F_SETFD, FD_CLOEXEC);
	fcntl(fds[1], F_SETFD, FD_CLOEXEC);
	return true;
#endif
}

/// Writes "<message><arg>\n" to stderr using only async-signal-safe calls, for use in the forked child
static void BfpSpawn_ChildSafeErrPrint(const char* message, const char* arg)
{
	write(STDERR_FILENO, message, strlen(message));
	write(STDERR_FILENO, arg, strlen(arg));
	write(STDERR_FILENO, "\n", 1);
}

/// Makes a pipe end the child's std handle. Must only be called in the forked child
static void BfpSpawn_RedirectChildFD(int fromFD, int toFD)
{
	if (fromFD == toFD)
	{
		// dup2 is a no-op here, so clear close-on-exec directly
		fcntl(toFD, F_SETFD, 0);
		return;
	}
	while ((dup2(fromFD, toFD) == -1) && (errno == EINTR)) {}
	close(fromFD);
}

BFP_EXPORT BfpSpawn* BFP_CALLTYPE BfpSpawn_Create(const char* inTargetPath, const char* args, const char* workingDir, const char* env, BfpSpawnFlags flags, BfpSpawnResult* outResult)
{
    Beefy::Array<Beefy::StringView> stringViews;

    //printf("BfpSpawn_Create: %s %s %x\n", inTargetPath, args, flags);

	// Validate working directory
	bool hasWorkingDir = (workingDir != NULL) && (workingDir[0] != 0);
	if (hasWorkingDir)
	{
		// The chdir itself happens in the child so the parent's cwd is never modified
		struct stat workingDirStat;
		if ((stat(workingDir, &workingDirStat) != 0) || (!S_ISDIR(workingDirStat.st_mode)))
		{
			OUTRESULT(BfpSpawnResult_UnknownError);
			return NULL;
		}
	}

	String newArgs;
	String tempFileName;

	if ((flags & BfpSpawnFlag_UseArgsFile) != 0)
	{
		char tempFileNameStr[256];
		int size = 256;
		BfpFileResult fileResult;
		BfpFile_GetTempFileName(tempFileNameStr, &size, &fileResult);
		if (fileResult == BfpFileResult_Ok)
		{
			tempFileName = tempFileNameStr;

			BfpFileResult fileResult;
			BfpFile* file = BfpFile_Create(tempFileNameStr, BfpFileCreateKind_CreateAlways, BfpFileCreateFlag_Write, BfpFileAttribute_Normal, &fileResult);
			if (file == NULL)
			{
				OUTRESULT(BfpSpawnResult_TempFileError);
				return NULL;
			}

			if ((flags & BfpSpawnFlag_UseArgsFile_Native) != 0)
			{
				UTF16String wStr = UTF8Decode(args);

				if ((flags & BfpSpawnFlag_UseArgsFile_BOM) != 0)
				{
					uint8 bom[2] = { 0xFF, 0xFE };
					BfpFile_Write(file, bom, 2, -1, NULL);
				}

				BfpFile_Write(file, wStr.c_str(), wStr.length() * 2, -1, NULL);
			}
			else
				BfpFile_Write(file, args, strlen(args), -1, NULL);
			BfpFile_Release(file);

			newArgs.Append("@");
			newArgs.Append(tempFileName);
			if (newArgs.Contains(' '))
			{
				newArgs.Insert(0, '\"');
				newArgs.Append('\"');
			}

			args = newArgs.c_str();
		}
	}

    int32 firstCharIdx = -1;
    bool inQuote = false;

	String targetPath = inTargetPath;
	if ((flags & BfpSpawnFlag_UseShellExecute) != 0)
	{
		// Strip the "|verb" suffix; verbs have no POSIX equivalent and are ignored
		int barPos = (int)targetPath.IndexOf('|');
		if (barPos != -1)
			targetPath.RemoveToEnd(barPos);
	}

    // When executing in a shell the arguments are not split
    if ((flags & BfpSpawnFlag_UseShellExecute) == 0)
    {
        int32 i = 0;
        for ( ; true; i++)
        {
            char c = args[i];
            if (c == '\0')
                break;
            if ((c == ' ') && (!inQuote))
            {
                if (firstCharIdx != -1)
                {
                    stringViews.Add(Beefy::StringView(args + firstCharIdx, i - firstCharIdx));
                    firstCharIdx = -1;
                }
            }
            else
            {
                if (firstCharIdx == -1)
                    firstCharIdx = i;
                if (c == '"')
                    inQuote = !inQuote;
                else if ((inQuote) && (c == '\\'))
                {
                    c = args[i + 1];
                    if (c == '"')
                        i++;
                }
            }
        }
        if (firstCharIdx != -1)
            stringViews.Add(Beefy::StringView(args + firstCharIdx, i - firstCharIdx));
    }

    Beefy::Array<char*> argvArr;

    if ((flags & BfpSpawnFlag_UseShellExecute) == 0 && (flags & BfpSpawnFlag_ArgsIncludesTarget) == 0)
        argvArr.Add(strdup(targetPath.c_str()));

    // When executing in a shell the arguments are not split nor are the quotes removed
    if ((flags & BfpSpawnFlag_UseShellExecute) == 0)
    {
        for (int32 i = 0; i < (int32)stringViews.size(); i++)
        {
            Beefy::StringView stringView = stringViews[i];
            char* str = NULL;
            for (int32 pass = 0; pass < 2; pass++)
            {
                char* strPtr = str;

                int32 strPos = 0;
                for (int32 char8Idx = 0; char8Idx < stringView.mLength; char8Idx++)
                {
                    char c = stringView.mPtr[char8Idx];
                    if (c == '"')
                        inQuote = !inQuote;
                    else
                    {
                        if ((inQuote) && (c == '\\') && (char8Idx < stringView.mLength - 1))
                        {
                            char nextC = stringView.mPtr[char8Idx + 1];
                            if (nextC == '"')
                            {
                                c = nextC;
                                char8Idx++;
                            }
                        }
                        if (strPtr != NULL)
                            *(strPtr++) = c;
                        strPos++;
                    }
                }
                if (pass == 0)
                    str = (char*)malloc(strPos + 1);
                else
                    *(strPtr++) = 0;
            }

            argvArr.Add(str);
        }
    }

    // Handle shell execution
    if ((flags & BfpSpawnFlag_UseShellExecute) != 0)
    {
        // Create command string
        int argsLength = strlen(args);
        int length = targetPath.mLength + 1 + argsLength;

        char* commandStr = (char*)malloc(length + 1);

        memcpy(commandStr, targetPath.c_str(), targetPath.mLength);
        commandStr[targetPath.mLength] = ' ';
        memcpy(&commandStr[targetPath.mLength + 1], args, argsLength);
        commandStr[length] = '\0';

        // Replace target path
        targetPath.Clear();
        targetPath.Append("/bin/sh");

        // Add arguments
        argvArr.Add(strdup("sh"));
        argvArr.Add(strdup("-c"));
        argvArr.Add(commandStr);
    }

    argvArr.Add(NULL);

    Beefy::Array<char*> envArr;
    if (env != NULL)
    {
        char* envPtr = (char*)env;
        while (true)
        {
            if (*envPtr == 0)
                break;

            envArr.Add(envPtr);
            envPtr += strlen(envPtr) + 1;
        }
    }
    envArr.Add(NULL);

    int stdInFD[2] = { -1, -1 };
    int stdOutFD[2] = { -1, -1 };
    int stdErrFD[2] = { -1, -1 };

	auto _CleanupFailedSpawn = [&]()
	{
		for (int fd : { stdInFD[0], stdInFD[1], stdOutFD[0], stdOutFD[1], stdErrFD[0], stdErrFD[1] })
		{
			if (fd != -1)
				close(fd);
		}
		for (auto val : argvArr)
			free(val);
		OUTRESULT(BfpSpawnResult_UnknownError);
	};

	bool failed = false;
	if ((flags & BfpSpawnFlag_RedirectStdInput) != 0)
		if (!BfpSpawn_CreatePipe(stdInFD))
			failed = true;
	if ((flags & BfpSpawnFlag_RedirectStdOutput) != 0)
		if (!BfpSpawn_CreatePipe(stdOutFD))
			failed = true;
	if ((flags & BfpSpawnFlag_RedirectStdError) != 0)
		if (!BfpSpawn_CreatePipe(stdErrFD))
			failed = true;
	if (failed)
	{
		//printf("Pipe failed\n");
		_CleanupFailedSpawn();
		return NULL;
	}

    BfpSpawn* spawn;
    pid_t pid = fork();
    if (pid == -1) // Error
    {
        _CleanupFailedSpawn();
        return NULL;
    }
    else if (pid == 0) // Child
    {
        if ((flags & BfpSpawnFlag_RedirectStdInput) != 0)
        {
            close(stdInFD[1]);
            BfpSpawn_RedirectChildFD(stdInFD[0], STDIN_FILENO);
        }

        if ((flags & BfpSpawnFlag_RedirectStdOutput) != 0)
        {
            close(stdOutFD[0]);
            BfpSpawn_RedirectChildFD(stdOutFD[1], STDOUT_FILENO);
        }
        if ((flags & BfpSpawnFlag_RedirectStdError) != 0)
        {
            close(stdErrFD[0]);
            BfpSpawn_RedirectChildFD(stdErrFD[1], STDERR_FILENO);
        }

        if ((hasWorkingDir) && (chdir(workingDir) != 0))
        {
            BfpSpawn_ChildSafeErrPrint("Couldn't change directory to ", workingDir);
            _exit(-1);
        }

        // If successful then this shouldn't return at all:
        if (env != NULL)
            execve(targetPath.c_str(), (char* const*)&argvArr[0], (char* const*)&envArr[0]);
        else
            execv(targetPath.c_str(), (char* const*)&argvArr[0]);

        BfpSpawn_ChildSafeErrPrint("Couldn't execute ", targetPath.c_str());

        _exit(-1);
    }
    else // Parent
    {
        spawn = new BfpSpawn();

        if ((flags & BfpSpawnFlag_RedirectStdInput) != 0)
        {
            spawn->mStdInFD = stdInFD[1];
            close(stdInFD[0]);
        }
        else
            spawn->mStdInFD = -1;

        if ((flags & BfpSpawnFlag_RedirectStdOutput) != 0)
        {
            spawn->mStdOutFD = stdOutFD[0];
            close(stdOutFD[1]);
        }
        else
            spawn->mStdOutFD = -1;

        if ((flags & BfpSpawnFlag_RedirectStdError) != 0)
        {
            spawn->mStdErrFD = stdErrFD[0];
            close(stdErrFD[1]);
        }
        else
            spawn->mStdErrFD = -1;
    }

    for (auto val : argvArr)
        free(val);

    spawn->mPid = pid;
    spawn->mExited = false;
    spawn->mStatus = 0;

    return spawn;
}

void BfpSpawn_Release(BfpSpawn* spawn)
{
	// Close pipe ends never taken through BfpSpawn_GetStdHandles, so the child sees EOF on stdin
	for (int fd : { spawn->mStdInFD, spawn->mStdOutFD, spawn->mStdErrFD })
	{
		if (fd != -1)
			close(fd);
	}

	if (!BfpSpawn_WaitFor(spawn, 0, NULL, NULL))
    {
		BfpGlobalSpawnData::Get()->AddDetachedProcess(spawn->mPid);
    }

    delete spawn;
}

BFP_EXPORT void BFP_CALLTYPE BfpSpawn_GetStdHandles(BfpSpawn* spawn, BfpFile** outStdIn, BfpFile** outStdOut, BfpFile** outStdErr)
{
    if (outStdIn != NULL)
    {
        // -1 means not redirected or already taken; 0 would be the parent's own stdin
        *outStdIn = (spawn->mStdInFD != -1) ? new BfpFile(spawn->mStdInFD) : NULL;
        spawn->mStdInFD = -1;
    }

    if (outStdOut != NULL)
    {
        *outStdOut = (spawn->mStdOutFD != -1) ? new BfpFile(spawn->mStdOutFD) : NULL;
        spawn->mStdOutFD = -1;
    }

    if (outStdErr != NULL)
    {
        *outStdErr = (spawn->mStdErrFD != -1) ? new BfpFile(spawn->mStdErrFD) : NULL;
        spawn->mStdErrFD = -1;
    }
}

BFP_EXPORT int BFP_CALLTYPE BfpSpawn_GetProcessId(BfpSpawn* spawn)
{
    return spawn->mPid;
}

// A child that a signal killed has no exit status, and WEXITSTATUS reads as 0 for it, so
//  a crashed child looked like a successful one. Report it the way a shell does instead
static int GetSpawnExitCode(int status)
{
	if (WIFSIGNALED(status))
		return 128 + WTERMSIG(status);
	return WEXITSTATUS(status);
}

bool BfpSpawn_WaitFor(BfpSpawn* spawn, int waitMS, int* outExitCode, BfpSpawnResult* outResult)
{
    if (spawn->mExited)
    {
		OUTRESULT(BfpSpawnResult_Ok);
		return true;
    }

	int flags = 0;
	if (waitMS != -1)
	{
		flags = WNOHANG;
	}

	// "Fast" path for 0 and -1 wait values
	if (waitMS <= 0)
	{
		OUTRESULT(BfpSpawnResult_Ok);
		pid_t result = waitpid(spawn->mPid, &spawn->mStatus, flags);
		if (result != spawn->mPid)
			return false;

		spawn->mExited = true;
		if (!WIFEXITED(spawn->mStatus) && !WIFSIGNALED(spawn->mStatus))
			return false;

		if (outExitCode != NULL)
			*outExitCode = GetSpawnExitCode(spawn->mStatus);
		return true;
	}

#if defined(BF_PLATFORM_LINUX) && defined(SYS_pidfd_open)
	const int childFd = (int)syscall(SYS_pidfd_open, spawn->mPid, 0);
	if (childFd == -1)
	{
		OUTRESULT(BfpSpawnResult_UnknownError);
		return false;
	}
	defer ( close(childFd) );

	struct pollfd pollFd = {
		.fd = childFd,
		.events = POLLIN,
		.revents =  0
	};

	if (poll(&pollFd, 1, (int)waitMS) == -1)
	{
		OUTRESULT(BfpSpawnResult_UnknownError);
		return false;
	}

	if ((pollFd.revents & POLLIN) == 0)
	{
		OUTRESULT(BfpSpawnResult_Ok);
		return false;
	}

	OUTRESULT(BfpSpawnResult_Ok);
	pid_t result = waitpid(spawn->mPid, &spawn->mStatus, flags);
	if (result != spawn->mPid)
	{
		OUTRESULT(BfpSpawnResult_UnknownError);
		return false;
	}

	spawn->mExited = true;
	if (!WIFEXITED(spawn->mStatus) && !WIFSIGNALED(spawn->mStatus))
		return false;

	if (outExitCode != NULL)
		*outExitCode = GetSpawnExitCode(spawn->mStatus);

	return true;
#else
	NOT_IMPL;
#endif
	return true;
}

// BfpFileWatcher

BFP_EXPORT BfpFileWatcher* BFP_CALLTYPE BfpFileWatcher_WatchDirectory(const char* path, BfpDirectoryChangeFunc callback, BfpFileWatcherFlags flags, void* userData, BfpFileResult* outResult)
{
    return FileWatchManager::Get()->WatchDirectory(path, callback, flags, userData, outResult);
}

BFP_EXPORT void BFP_CALLTYPE BfpFileWatcher_Release(BfpFileWatcher* fileWatcher)
{
    FileWatchManager::Get()->Remove(fileWatcher);
}

// BfpThread

// Joining a thread twice is undefined, and so is joining it from two waiters at once, so each thread is
//  joined exactly once. The first waiter to get to it joins it while any others wait on gThreadJoinCond, and
//  once it's joined (or detached) every wait succeeds without touching it again
struct BfpThreadJoinState
{
    pthread_t mPThread; // Only for a foreign thread's state, which is looked up by it
    bool mJoining;
    bool mJoined; // Joined, or detached by BfpThread_Release
    int mUseCount; // Waits holding a foreign thread's state, which can't be removed until they're done
};

static pthread_mutex_t gThreadJoinMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t gThreadJoinCond = PTHREAD_COND_INITIALIZER;

// A foreign thread (a BfpThread_GetCurrent handle for a thread we didn't create) has no BfpThread to keep its
//  join state in, so it's kept here by pthread_t. Only a joined thread's state is kept, until BfpThread_GetCurrent
//  hands out its pthread_t again for a new thread
static Beefy::Array<BfpThreadJoinState*> gForeignJoinStates;
static int gForeignJoinStateCount;

// Called with gThreadJoinMutex held
static BfpThreadJoinState* BfpThread_GetForeignJoinState(pthread_t pt)
{
    for (auto state : gForeignJoinStates)
    {
        if (pthread_equal(state->mPThread, pt) != 0)
            return state;
    }

    BfpThreadJoinState* state = new BfpThreadJoinState();
    state->mPThread = pt;
    state->mJoining = false;
    state->mJoined = false;
    state->mUseCount = 0;
    gForeignJoinStates.Add(state);
    __atomic_store_n(&gForeignJoinStateCount, (int)gForeignJoinStates.mSize, __ATOMIC_RELEASE);
    return state;
}

// Called with gThreadJoinMutex held
static void BfpThread_RemoveForeignJoinState(BfpThreadJoinState* state)
{
    gForeignJoinStates.Remove(state);
    __atomic_store_n(&gForeignJoinStateCount, (int)gForeignJoinStates.mSize, __ATOMIC_RELEASE);
    delete state;
}

static void BfpThread_ForgetForeignJoinState(pthread_t pt)
{
    pthread_mutex_lock(&gThreadJoinMutex);
    for (auto state : gForeignJoinStates)
    {
        if ((pthread_equal(state->mPThread, pt) != 0) && (state->mUseCount == 0))
        {
            BfpThread_RemoveForeignJoinState(state);
            break;
        }
    }
    pthread_mutex_unlock(&gThreadJoinMutex);
}

struct BfpThread
{
    BfpThreadJoinState mJoinState;
    BfpThreadStartProc mStartProc;
    void* mThreadParam;
#ifndef BFP_HAS_PTHREAD_TIMEDJOIN_NP
    BfpEvent* mDoneEvent;
#endif

    pthread_t mPThread;
    int mRefCount;
    int mPriority;

    BfpThread()
    {
    }

    ~BfpThread()
    {
#ifndef BFP_HAS_PTHREAD_TIMEDJOIN_NP
    BfpEvent_Release(mDoneEvent);
#endif
    }

    void Release()
    {
        int refCount = __sync_fetch_and_sub(&mRefCount, 1) - 1;
        if (refCount == 0)
            delete this;
    }
};

struct BfpThreadInfo
{
    intptr mStackBase;
    int mStackLimit;
	pthread_t mPThread;
};

static __thread BfpThread* gCurrentThread;
static __thread BfpThreadInfo gCurrentThreadInfo;

void* ThreadFunc(void* threadParam)
{
    BfpThread* thread = (BfpThread*)threadParam;
    ThreadAltSignalStack altSignalStack;

    gCurrentThread = thread;
    thread->mStartProc(thread->mThreadParam);
#ifndef BFP_HAS_PTHREAD_TIMEDJOIN_NP
    BfpEvent_Set(thread->mDoneEvent, true);
#endif

    thread->Release();
    return NULL;
}

BFP_EXPORT BfpThread* BFP_CALLTYPE BfpThread_Create(BfpThreadStartProc startProc, void* threadParam, intptr stackSize, BfpThreadCreateFlags flags, BfpThreadId* outThreadId)
{
    BfpThread* thread = new BfpThread();
    thread->mJoinState.mJoining = false;
    thread->mJoinState.mJoined = false;
    thread->mJoinState.mUseCount = 0;
    thread->mStartProc = startProc;
    thread->mThreadParam = threadParam;
    thread->mRefCount = 2;
    thread->mPriority = 0;
#ifndef BFP_HAS_PTHREAD_TIMEDJOIN_NP
    thread->mDoneEvent = BfpEvent_Create(BfpEventFlag_None);
#endif

    BF_ASSERT(sizeof(pthread_t) <= sizeof(void*));
    pthread_attr_t params;
    pthread_attr_init(&params);
    pthread_attr_setstacksize(&params, stackSize);
    //pthread_attr_setdetachstate(&params,PTHREAD_CREATE_DETACHED);

    pthread_create(&thread->mPThread, &params, ThreadFunc, (void*)thread);

    pthread_attr_destroy(&params);

    if (outThreadId != NULL)
        *outThreadId = (BfpThreadId)thread->mPThread;

    return thread;
}

#define FIXTHREAD() \
    pthread_t pt; \
    if (((intptr)thread & 1) != 0) \
    { \
        pt = (pthread_t)((intptr)thread & ~3); \
        thread = NULL; \
    } else \
    pt = thread->mPThread

BFP_EXPORT void BFP_CALLTYPE BfpThread_Release(BfpThread* thread)
{
    FIXTHREAD();
    if (thread == NULL)
        return;

    pthread_mutex_lock(&gThreadJoinMutex);
    // A thread can't be both detached and joined, so one that a waiter is joining right now (which only
    //  releasing a thread that's still being waited on can cause) is left to that join to reclaim
    if ((!thread->mJoinState.mJoined) && (!thread->mJoinState.mJoining))
    {
        pthread_detach(thread->mPThread);
        thread->mJoinState.mJoined = true;
    }
    pthread_mutex_unlock(&gThreadJoinMutex);

    thread->Release();
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_SetName(BfpThread* thread, const char* name, BfpThreadResult* outResult)
{
#ifdef __linux__
	// The kernel limits a thread name to 15 bytes
	char shortName[16];
	strncpy(shortName, name, sizeof(shortName) - 1);
	shortName[sizeof(shortName) - 1] = '\0';
	pthread_t pt = pthread_self();
	if (thread != NULL)
		pt = (((intptr)thread & 1) != 0) ? (pthread_t)((intptr)thread & ~3) : thread->mPThread;
	if (pthread_setname_np(pt, shortName) != 0)
	{
		OUTRESULT(BfpThreadResult_UnknownError);
		return;
	}
#endif
	OUTRESULT(BfpThreadResult_Ok);
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_GetName(BfpThread* thread, char* outName, int* inOutNameSize, BfpThreadResult* outResult)
{
	String str = "";
#ifdef __linux__
	char name[16] = { 0 };
	pthread_t pt = pthread_self();
	if (thread != NULL)
		pt = (((intptr)thread & 1) != 0) ? (pthread_t)((intptr)thread & ~3) : thread->mPThread;
	if (pthread_getname_np(pt, name, sizeof(name)) == 0)
		str = name;
#endif
	TryStringOut(str, outName, inOutNameSize, (BfpResult*)outResult);
}

BFP_EXPORT BfpThread* BFP_CALLTYPE BfpThread_GetCurrent()
{
    if (gCurrentThread == NULL)
    {
        // Not a "true" BfpThread, this is either the main thread or a thread we didn't create
        pthread_t pt = pthread_self();
        // This thread is running, so any join state kept for its pthread_t belongs to an earlier thread that was
        //  joined, and mustn't make waits on this one succeed
        if (__atomic_load_n(&gForeignJoinStateCount, __ATOMIC_ACQUIRE) != 0)
            BfpThread_ForgetForeignJoinState(pt);
        return (BfpThread*)((intptr)pt | 1);
    }
    return gCurrentThread;
}

BFP_EXPORT BfpThreadId BFP_CALLTYPE BfpThread_GetCurrentId()
{
    if (gCurrentThread == NULL)
    {
        return (BfpThreadId)((intptr)pthread_self());
    }
    return (BfpThreadId)gCurrentThread->mPThread;
}

BFP_EXPORT bool BFP_CALLTYPE BfpThread_WaitFor(BfpThread* thread, int waitMS)
{
    FIXTHREAD();

    // A thread never sees itself finish. Joining itself fails anyway, and an infinite wait while another
    //  waiter is joining it would wait on a join that's waiting on this thread
    if (pthread_equal(pt, pthread_self()) != 0)
        return false;

    // A negative wait is infinite, as with BfpEvent_WaitFor and on Windows
    bool infinite = waitMS < 0;

#ifndef BFP_HAS_PTHREAD_TIMEDJOIN_NP
    // Without a timed join, a timed wait watches the thread's done event, which doesn't join it
    if (!infinite)
    {
        if (thread == NULL)
            BF_FATAL("Invalid thread with non-infinite wait");
        return BfpEvent_WaitFor(thread->mDoneEvent, waitMS);
    }
#endif

    // An absolute CLOCK_REALTIME deadline, which both pthread_timedjoin_np and pthread_cond_timedwait expect
    timespec deadline = {};
    if (!infinite)
    {
        if (clock_gettime(CLOCK_REALTIME, &deadline) != 0)
            return false;
        deadline.tv_sec += waitMS / 1000;
        deadline.tv_nsec += (waitMS % 1000) * 1000000;
        if (deadline.tv_nsec >= 1000000000)
        {
            deadline.tv_sec++;
            deadline.tv_nsec -= 1000000000;
        }
    }

    pthread_mutex_lock(&gThreadJoinMutex);

    BfpThreadJoinState* state = (thread != NULL) ? &thread->mJoinState : BfpThread_GetForeignJoinState(pt);
    state->mUseCount++;

    // Another waiter is joining it, so wait for that to finish. If that was a timed join that gave up, the
    //  thread isn't joined yet and this waiter takes over joining it
    while (state->mJoining)
    {
        if (infinite)
            pthread_cond_wait(&gThreadJoinCond, &gThreadJoinMutex);
        else if (pthread_cond_timedwait(&gThreadJoinCond, &gThreadJoinMutex, &deadline) != 0)
            break;
    }

    if ((!state->mJoined) && (!state->mJoining))
    {
        state->mJoining = true;
        pthread_mutex_unlock(&gThreadJoinMutex);

        // A thread that can't be joined (a foreign thread that's detached) fails here rather than being
        //  reported as joined
        int result;
#ifdef BFP_HAS_PTHREAD_TIMEDJOIN_NP
        if (!infinite)
            result = pthread_timedjoin_np(pt, NULL, &deadline);
        else
#endif
            result = pthread_join(pt, NULL);

        pthread_mutex_lock(&gThreadJoinMutex);
        state->mJoining = false;
        if (result == 0)
            state->mJoined = true;
        // Wake the other waiters, to return or to take over the join
        pthread_cond_broadcast(&gThreadJoinCond);
    }

    bool joined = state->mJoined;
    state->mUseCount--;
    // A foreign thread's state is only worth keeping once it's joined
    if ((thread == NULL) && (!state->mJoined) && (state->mUseCount == 0))
        BfpThread_RemoveForeignJoinState(state);
    pthread_mutex_unlock(&gThreadJoinMutex);
    return joined;
}

BFP_EXPORT void BFP_CALLTYPE BfpSpawn_Kill(BfpSpawn* spawn, int exitCode, BfpKillFlags killFlags, BfpSpawnResult* outResult)
{
	if (spawn->mExited)
	{
		OUTRESULT(BfpSpawnResult_Ok);
		return;
	}

	if ((killFlags & BfpKillFlag_KillChildren) == BfpKillFlag_KillChildren)
	{
		do
		{
			if (kill(spawn->mPid, SIGSTOP) != 0)
			{
				if (errno != ESRCH)
				{
					break;
				}
			}

#ifdef BF_PLATFORM_LINUX
			// Enumerates '/proc' dir and finds descendant processes to our spawn
			// Sends SIGSTOP to prevent further child spawning
			// after all children are collected and stopped sends SIGKILL to each of them
			// if we were to send SIGKILL right as we are enumerating there is a possibility
			// that the children are reparented and we don't find them

			HashSet<pid_t> processTree;

			DIR* procDir = opendir("/proc");
			if (!procDir)
			{
				break;
			}

			bool didAdd = true;
			while (didAdd)
			{
				didAdd = false;

				struct dirent* entry;
				while ((entry = readdir(procDir)) != NULL)
				{
					const char* name = entry->d_name;
					bool isPid = name[0] != '\0';
					for (const char* p = name; *p; ++p)
					{
						if (*p < '0' || *p > '9')
						{
							isPid = false;
							break;
						}
					}

					if (!isPid)
						continue;

					const pid_t pid = static_cast<pid_t>(atoi(name));
					if (pid == 0)
						continue;

					if (processTree.Contains(pid))
						continue;

					char statPath[64];
					snprintf(statPath, sizeof(statPath), "/proc/%s/stat", entry->d_name);
					FILE* f = fopen(statPath, "r");
					if (!f)
					{
						continue;
					}
					defer ( fclose(f) );

					char buffer[1024];
					if (fgets(buffer, sizeof(buffer), f) == NULL)
					{
						continue;
					}

					char* lastParen = strrchr(buffer, ')');
					if (lastParen == NULL)
					{
						continue;
					}

					lastParen += 4; // Skip ') S '
					if (lastParen >= (buffer + sizeof(buffer)))
					{
						continue;
					}

					if (*lastParen == '0')
						continue;

					const pid_t parentPid = static_cast<pid_t>(atoi(lastParen));
					if ((parentPid != 0) && ((parentPid == spawn->mPid) || processTree.Contains(parentPid)))
					{
						// Prevent spawning new children
						if (kill(pid, SIGSTOP) != 0)
						{
							if (errno != ESRCH)
							{
								continue;
							}
						}

						didAdd |= processTree.Add(pid);
					}
				}

				rewinddir(procDir);
			}

			closedir(procDir);

			for (pid_t pid : processTree)
			{
				kill(pid, SIGKILL) ;
			}

#else
            NOT_IMPL;
#endif
		}
		while (false);
	}

	if (kill(spawn->mPid, SIGKILL) != 0)
	{
		if (errno != ESRCH)
		{
			OUTRESULT(BfpSpawnResult_UnknownError);
			return;
		}
	}

	OUTRESULT(BfpSpawnResult_Ok);
}

BFP_EXPORT BfpThreadPriority BFP_CALLTYPE BfpThread_GetPriority(BfpThread* thread, BfpThreadResult* outResult)
{
    FIXTHREAD();

    OUTRESULT(BfpThreadResult_Ok);
    if (thread == NULL)
        return (BfpThreadPriority)0;

    return (BfpThreadPriority)thread->mPriority;
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_SetPriority(BfpThread* thread, BfpThreadPriority threadPriority, BfpThreadResult* outResult)
{
    // In effect, we have two 'nice' settings: 0 (normal) or 10 (low)
    //  High-priority settings just don't do anything
    //pid_t tid = syscall(SYS_gettid);
    //int ret = setpriority(PRIO_PROCESS, tid, -std::min(nPriority, 0) * 10);
    OUTRESULT(BfpThreadResult_Ok);
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_Suspend(BfpThread* thread, BfpThreadResult* outResult)
{
    NOT_IMPL;
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_Resume(BfpThread* thread, BfpThreadResult* outResult)
{
    NOT_IMPL;
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_GetIntRegisters(BfpThread* thread, intptr* outStackPtr, intptr* outIntRegs, int* inOutIntRegCount, BfpThreadResult* outResult)
{
    NOT_IMPL;
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_Sleep(int sleepMS)
{
    usleep(sleepMS * 1000);
}

BFP_EXPORT bool BFP_CALLTYPE BfpThread_Yield()
{
    return sched_yield() == 0;
}

///

BFP_EXPORT BfpThreadInfo* BFP_CALLTYPE BfpThreadInfo_Create()
{
	BfpThreadInfo* threadInfo = new BfpThreadInfo();
	threadInfo->mStackBase = 0;
	threadInfo->mStackLimit = 0;
	threadInfo->mPThread = pthread_self();
    return threadInfo;
}

BFP_EXPORT void BFP_CALLTYPE BfpThreadInfo_Release(BfpThreadInfo* threadInfo)
{
	delete threadInfo;
}

BFP_EXPORT void BFP_CALLTYPE BfpThreadInfo_GetStackInfo(BfpThreadInfo* threadInfo, intptr* outStackBase, int* outStackLimit, BfpThreadInfoFlags flags, BfpThreadResult* outResult)
{
#ifdef BFP_HAS_PTHREAD_GETATTR_NP
	if (threadInfo == NULL)
	{
		threadInfo = &gCurrentThreadInfo;
		threadInfo->mPThread = pthread_self();
	}

	if (threadInfo->mStackBase == 0)
	{
		void* stackBase = 0;
		size_t stackLimit = 0;

		pthread_attr_t attr;
		pthread_getattr_np(threadInfo->mPThread, &attr);
		pthread_attr_getstack(&attr, &stackBase, &stackLimit);

		threadInfo->mStackBase = (intptr)stackBase + stackLimit;
		threadInfo->mStackLimit = (int)stackLimit;
		pthread_attr_destroy(&attr);
	}

	*outStackBase = threadInfo->mStackBase;
	*outStackLimit = threadInfo->mStackLimit;

	OUTRESULT(BfpThreadResult_Ok);
#else
	OUTRESULT(BfpThreadResult_UnknownError);
#endif
}

///

struct BfpCritSect
{
    pthread_mutex_t mPMutex;
};

BFP_EXPORT BfpCritSect* BFP_CALLTYPE BfpCritSect_Create()
{
    BfpCritSect* critSect = new BfpCritSect();

    pthread_mutexattr_t     attributes;
    pthread_mutexattr_init(&attributes);
    pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&critSect->mPMutex, &attributes);
    pthread_mutexattr_destroy(&attributes);

    return critSect;
}

BFP_EXPORT void BFP_CALLTYPE BfpCritSect_Release(BfpCritSect* critSect)
{
    pthread_mutex_destroy(&critSect->mPMutex);
    delete critSect;
}

BFP_EXPORT void BFP_CALLTYPE BfpCritSect_Enter(BfpCritSect* critSect)
{
    pthread_mutex_lock(&critSect->mPMutex);
}

BFP_EXPORT bool BFP_CALLTYPE BfpCritSect_TryEnter(BfpCritSect* critSect, int waitMS)
{
    if (waitMS == -1)
    {
        BfpCritSect_Enter(critSect);
        return true;
    }
    else if (waitMS == 0)
    {
        return pthread_mutex_trylock(&critSect->mPMutex) == 0;
    }

    uint32 start = Beefy::BFTickCount();
    while ((int)(Beefy::BFTickCount() - start) < waitMS)
    {
        if (pthread_mutex_trylock(&critSect->mPMutex) == 0)
        {
            return true;
        }
    }
    return false;
}

BFP_EXPORT void BFP_CALLTYPE BfpCritSect_Leave(BfpCritSect* critSect)
{
    pthread_mutex_unlock(&critSect->mPMutex);
}

BFP_EXPORT BfpTLS* BFP_CALLTYPE BfpTLS_Create(BfpTLSProc exitProc)
{
    pthread_key_t key = 0;
    pthread_key_create(&key, exitProc);
    return (BfpTLS*)(intptr)key;
}

BFP_EXPORT void BFP_CALLTYPE BfpTLS_Release(BfpTLS* tls)
{
    pthread_key_delete((pthread_key_t)(intptr)tls);
}

BFP_EXPORT void BFP_CALLTYPE BfpTLS_SetValue(BfpTLS* tls, void* value)
{
    pthread_setspecific((pthread_key_t)(intptr)tls, value);
}

BFP_EXPORT void* BFP_CALLTYPE BfpTLS_GetValue(BfpTLS* tls)
{
    return pthread_getspecific((pthread_key_t)(intptr)tls);
}

struct BfpEvent
{
    pthread_mutex_t mMutex;
    pthread_cond_t mCondVariable;
    bool mSet;
    bool mManualReset;
};

BFP_EXPORT BfpEvent* BFP_CALLTYPE BfpEvent_Create(BfpEventFlags flags)
{
    BfpEvent* event = new BfpEvent();
    pthread_mutex_init(&event->mMutex, NULL);
    pthread_cond_init(&event->mCondVariable, NULL);
    event->mSet = (flags & (BfpEventFlag_InitiallySet_Auto | BfpEventFlag_InitiallySet_Manual)) != 0;
    event->mManualReset = (flags & BfpEventFlag_InitiallySet_Manual) != 0;
    return event;
}

BFP_EXPORT void BFP_CALLTYPE BfpEvent_Release(BfpEvent* event)
{
    pthread_cond_destroy(&event->mCondVariable);
    pthread_mutex_destroy(&event->mMutex);
    delete event;
}

BFP_EXPORT void BFP_CALLTYPE BfpEvent_Set(BfpEvent* event, bool requireManualReset)
{
    pthread_mutex_lock(&event->mMutex);
    event->mSet = true;
    if (requireManualReset)
        event->mManualReset = true;
    if (event->mManualReset)
        pthread_cond_broadcast(&event->mCondVariable);
    else
        pthread_cond_signal(&event->mCondVariable);
    pthread_mutex_unlock(&event->mMutex);
}

BFP_EXPORT void BFP_CALLTYPE BfpEvent_Reset(BfpEvent* event, BfpEventResult* outResult)
{
    event->mSet = false;
    event->mManualReset = false;
}

BFP_EXPORT bool BFP_CALLTYPE BfpEvent_WaitFor(BfpEvent* event, int waitMS)
{
    int result = pthread_mutex_lock(&event->mMutex);
    BF_ASSERT(result == 0);

    // A negative wait is infinite, as on Windows where it converts to a huge DWORD
    bool infinite = waitMS < 0;

    // pthread_cond_timedwait takes an absolute deadline. It's computed once, so a spurious wakeup doesn't restart the
    //  wait, and tv_nsec must stay below a second - otherwise the wait fails at once with EINVAL
    timespec deadline = {};
    if (!infinite)
    {
        clock_gettime(CLOCK_REALTIME, &deadline);
        deadline.tv_sec += waitMS / 1000;
        deadline.tv_nsec += (waitMS % 1000) * 1000000;
        if (deadline.tv_nsec >= 1000000000)
        {
            deadline.tv_sec++;
            deadline.tv_nsec -= 1000000000;
        }
    }

    while (!event->mSet)
    {
        if (infinite)
        {
            pthread_cond_wait(&event->mCondVariable, &event->mMutex);
        }
        else
        {
            result = pthread_cond_timedwait(&event->mCondVariable, &event->mMutex, &deadline);
            if ((result != 0) && (!event->mSet))
            {
                // Timeout
                pthread_mutex_unlock(&event->mMutex);
                return false;
            }
        }
    }
    if (!event->mManualReset)
        event->mSet = false;
    pthread_mutex_unlock(&event->mMutex);
    return true;
}

BFP_EXPORT BfpDynLib* BFP_CALLTYPE BfpDynLib_Load(const char* fileName)
{
    BfpDynLib* mod = NULL;

    static const char* prefixes[] = {NULL, "lib"};
    static const char* suffixes[] = {NULL, ".so", ".dylib"};

    for (int prefixIdx = 0; prefixIdx < sizeof(prefixes)/sizeof(prefixes[0]); prefixIdx++)
    {
        for (int suffixIdx = 0; suffixIdx < sizeof(suffixes)/sizeof(suffixes[0]); suffixIdx++)
        {
            const char* prefix = prefixes[prefixIdx];
            const char* suffix = suffixes[suffixIdx];

            Beefy::String checkName = fileName;
            if (prefix != NULL)
                checkName = Beefy::String(prefix) + checkName;
            if (suffix != NULL)
            {
                int dotPos = checkName.LastIndexOf('.');
                if (dotPos != -1)
                    checkName.RemoveToEnd(dotPos);
                checkName += suffix;
            }

            mod = (BfpDynLib*)dlopen(checkName.c_str(), RTLD_LAZY);
            if (mod != NULL)
                return mod;
        }
    }

     /*mod = (BfpDynLib*)dlopen("/var/Beef/qt-build/Debug/bin/libIDEHelper.so", RTLD_LAZY);;
     if (mod == NULL)
     {
         printf("Err: %s\n", dlerror());
         fflush(stdout);
     }*/

    return NULL;
}

BFP_EXPORT void BFP_CALLTYPE BfpDynLib_Release(BfpDynLib* lib)
{
    dlclose((void*)lib);
}

BFP_EXPORT void BFP_CALLTYPE BfpDynLib_GetFilePath(BfpDynLib* lib, char* outPath, int* inOutPathSize, BfpLibResult* outResult)
{
    Beefy::String path;

#ifdef BFP_HAS_DLINFO
    link_map* linkMap = NULL;
    dlinfo((void*)lib, RTLD_DI_LINKMAP, &linkMap);
    if (linkMap == NULL)
    {
        OUTRESULT(BfpLibResult_UnknownError);
        return;
    }

    path = linkMap->l_name;
#else
    Dl_info info;
    if (dladdr((void*)lib, &info) == 0)
    {
        OUTRESULT(BfpLibResult_UnknownError);
        return;
    }

    path = info.dli_fname;
#endif

    TryStringOut(path, outPath, inOutPathSize, (BfpResult*)outResult);
}

BFP_EXPORT void* BFP_CALLTYPE BfpDynLib_GetProcAddress(BfpDynLib* lib, const char* name)
{
    return dlsym((void*)lib, name);
}

#endif // BF_PLATFORM_WASI

BFP_EXPORT void BFP_CALLTYPE BfpDirectory_Create(const char* path, BfpFileResult* outResult)
{
    if (mkdir(path, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH) != 0)
    {
        switch (errno)
        {
        case EEXIST:
            OUTRESULT(BfpFileResult_AlreadyExists);
            break;
        case ENOENT:
            OUTRESULT(BfpFileResult_NotFound);
            break;
        default:
            OUTRESULT(BfpFileResult_UnknownError);
            break;
        }
    }
    else
        OUTRESULT(BfpFileResult_Ok);
}

BFP_EXPORT void BFP_CALLTYPE BfpDirectory_Rename(const char* oldName, const char* newName, BfpFileResult* outResult)
{
    if (rename(oldName, newName) != 0)
    {
        switch (errno)
        {
        case EEXIST:
            OUTRESULT(BfpFileResult_AlreadyExists);
            break;
        case ENOTEMPTY:
            OUTRESULT(BfpFileResult_NotEmpty);
            break;
        case EISDIR:
        case ENOTDIR:
            OUTRESULT(BfpFileResult_InvalidParameter);
            break;
        default:
            OUTRESULT(BfpFileResult_UnknownError);
            break;
        }
    }
    else
        OUTRESULT(BfpFileResult_Ok);
}

BFP_EXPORT void BFP_CALLTYPE BfpDirectory_Delete(const char* path, BfpFileResult* outResult)
{
    if (rmdir(path) != 0)
    {
        switch (errno)
        {
        case ENOENT:
            OUTRESULT(BfpFileResult_NotFound);
            break;
        default:
            OUTRESULT(BfpFileResult_UnknownError);
            break;
        }
    }
    else
        OUTRESULT(BfpFileResult_Ok);
}

BFP_EXPORT void BFP_CALLTYPE BfpDirectory_GetCurrent(char* outPath, int* inOutPathSize, BfpFileResult* outResult)
{
    char* str = getcwd(NULL, 0);
    Beefy::String path = str;
    free(str);
    TryStringOut(path, outPath, inOutPathSize, (BfpResult*)outResult);
}

BFP_EXPORT void BFP_CALLTYPE BfpDirectory_SetCurrent(const char* path, BfpFileResult* outResult)
{
    if (chdir(path) != 0)
        OUTRESULT(BfpFileResult_NotFound);
    else
        OUTRESULT(BfpFileResult_Ok);
}

BFP_EXPORT bool BFP_CALLTYPE BfpDirectory_Exists(const char* path)
{
    struct stat statbuf = {0};
    int result = stat(path, &statbuf);
    if (result != 0)
        return false;
    return S_ISDIR(statbuf.st_mode);
}

BFP_EXPORT void BFP_CALLTYPE BfpDirectory_GetSysDirectory(BfpSysDirectoryKind sysDirKind, char* outPath, int* inOutPathLen, BfpFileResult* outResult)
{
	String path = "~";
	TryStringOut(path, outPath, inOutPathLen, (BfpResult*)outResult);
}

BFP_EXPORT BfpFile* BFP_CALLTYPE BfpFile_Create(const char* inName, BfpFileCreateKind createKind, BfpFileCreateFlags createFlags, BfpFileAttributes createdFileAttrs, BfpFileResult* outResult)
{
	auto _DoCreate = [&](String& name)
	{
		int flags = 0;
		int mode = 0;
		int pipePairHandle = -1;

		if ((createFlags & (BfpFileCreateFlag_Read | BfpFileCreateFlag_Write)) == (BfpFileCreateFlag_Read | BfpFileCreateFlag_Write))
			flags |= O_RDWR;
		else if ((createFlags & BfpFileCreateFlag_Read) != 0)
			flags |= O_RDONLY;
		else if ((createFlags & BfpFileCreateFlag_Write) != 0)
			flags |= O_WRONLY;

		if ((createFlags & BfpFileCreateFlag_Append) != 0)
			flags |= O_APPEND;
		if ((createFlags & BfpFileCreateFlag_Truncate) != 0)
			flags |= O_TRUNC;
		if ((createFlags & (BfpFileCreateFlag_NonBlocking | BfpFileCreateFlag_AllowTimeouts)) != 0)
			flags |= O_NONBLOCK;

		if ((createFlags & BfpFileCreateFlag_Pipe) != 0)
		{
#ifdef BF_PLATFORM_WASI
			// WASI has no named pipes
			OUTRESULT(BfpFileResult_UnknownError);
			return -1;
#else
#ifdef BF_PLATFORM_ANDROID
			// Android has no /tmp: a pipe goes in the temp folder (TMPDIR, which an app sets to its
			// cache and adb's shell to /data/local/tmp), else /data/local/tmp.
			const char* tempDir = getenv("TMPDIR");
			name = String((tempDir != NULL) && (tempDir[0] != '\0') ? tempDir : "/data/local/tmp") + "/" + name;
#else
			name = "/tmp/" + name;
#endif
			if ((createKind == BfpFileCreateKind_CreateAlways) ||
				(createKind == BfpFileCreateKind_CreateIfNotExists))
			{
				for (int pass = 0; pass < 2; pass++)
				{
					int result = mknod(name.c_str(), S_IFIFO | 0666, 0);
					if (result == 0)
						break;

					int err = errno;
					if (err == EEXIST)
					{
						err = remove(name.c_str());
						if (err == 0)
							continue;
						OUTRESULT(BfpFileResult_AlreadyExists);
						return -1;
					}

					OUTRESULT(BfpFileResult_UnknownError);
					return -1;
				}
			}
#endif
		}
		else
		{
			if (createKind == BfpFileCreateKind_CreateAlways)
				flags |= O_CREAT;
			else if (createKind == BfpFileCreateKind_CreateIfNotExists)
				flags |= O_CREAT | O_EXCL;
		}

		mode = S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH;

		// Close-on-exec, as Windows handles are not inherited by default: without it every process
		// this one starts (a build, a shell, a file manager) holds each file it had open.
		flags |= O_CLOEXEC;

		int result = open(name.c_str(), flags, mode);
        //printf("BfpFile_Create %s %d %d %d\n", name.c_str(), result, flags, mode);

		if (result <= 0)
		{
			switch (errno)
			{
			case EEXIST:
				OUTRESULT(BfpFileResult_AlreadyExists);
				break;
			case ENOENT:
				OUTRESULT(BfpFileResult_NotFound);
				break;
			case EACCES:
				OUTRESULT(BfpFileResult_AccessError);
				break;
			default:
				OUTRESULT(BfpFileResult_UnknownError);
				break;
			}
			return -1;
		}
        return result;
	};

    // POSIX doesn't need the OpenAlways kind.
    if (createKind == BfpFileCreateKind_OpenAlways)
        createKind = BfpFileCreateKind_CreateAlways;

	BfpFile* bfpFile = NULL;

	int result;
	if ((createFlags & BfpFileCreateFlag_Pipe) != 0)
	{
		int readHandle;
		int writeHandle;

		String name = inName;
		String altName = name + "__";

		bool isCreating = false;
		if ((createKind == BfpFileCreateKind_CreateAlways) ||
			(createKind == BfpFileCreateKind_CreateIfNotExists))
		{
			readHandle = _DoCreate(name);
			writeHandle = _DoCreate(altName);
			isCreating = true;
		}
		else
		{
			readHandle = _DoCreate(altName);
			writeHandle = _DoCreate(name);
		}

		if ((readHandle != -1) && (writeHandle != -1))
		{
			OUTRESULT(BfpFileResult_Ok);

			BfpPipeInfo* pipeInfo = new BfpPipeInfo();
			pipeInfo->mWriteHandle = writeHandle;
			if (isCreating)
				pipeInfo->mPipePath = name;
			bfpFile = new BfpFile();
			bfpFile->mHandle = readHandle;
			bfpFile->mPipeInfo = pipeInfo;
		}
		else
		{
			if (readHandle != -1)
				close(readHandle);
			if (writeHandle != -1)
				close(writeHandle);

			return NULL;
		}
	}
	else
	{
		String name = inName;
		int handle = _DoCreate(name);
		if (handle == -1)
			return NULL;

		OUTRESULT(BfpFileResult_Ok);
		bfpFile = new BfpFile();
		bfpFile->mHandle = handle;
	}

	OUTRESULT(BfpFileResult_Ok);
	if ((createFlags & (BfpFileCreateFlag_NonBlocking | BfpFileCreateFlag_AllowTimeouts)) != 0)
        bfpFile->mNonBlocking = true;
	if ((createFlags & BfpFileCreateFlag_AllowTimeouts) != 0)
        bfpFile->mAllowTimeout = true;
    return bfpFile;
}

BFP_EXPORT BfpFile* BFP_CALLTYPE BfpFile_GetStd(BfpFileStdKind kind, BfpFileResult* outResult)
{
	int h = -1;
	switch (kind)
	{
	case BfpFileStdKind_StdOut:
		h = STDOUT_FILENO;
		break;
	case BfpFileStdKind_StdError:
		h = STDERR_FILENO;
		break;
	case BfpFileStdKind_StdIn:
		h = STDIN_FILENO;
		break;
	}
	if (h == -1)
	{
		OUTRESULT(BfpFileResult_NotFound);
		return NULL;
	}

	BfpFile* bfpFile = new BfpFile();
	bfpFile->mHandle = h;
	bfpFile->mIsStd = true;

	return bfpFile;
}

BFP_EXPORT intptr BFP_CALLTYPE BfpFile_GetSystemHandle(BfpFile* file)
{
    return (intptr)file->mHandle;
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_Release(BfpFile* file)
{
	if ((file->mHandle != -1) && (!file->mIsStd))
		close(file->mHandle);
	if (file->mPipeInfo != NULL)
	{
		if (file->mPipeInfo->mWriteHandle != -1)
			close(file->mPipeInfo->mWriteHandle);

		if (!file->mPipeInfo->mPipePath.IsEmpty())
		{
			int worked = remove(file->mPipeInfo->mPipePath.c_str());
			remove((file->mPipeInfo->mPipePath + "__").c_str());
			//printf("Removing %s %d\n", file->mPipeInfo->mPipePath.c_str(), worked);
		}
	}

	delete file;
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_Close(BfpFile* file, BfpFileResult* outResult)
{
	if (file->mHandle != -1)
	{
		close(file->mHandle);
		file->mHandle = -1;
		if (file->mPipeInfo != NULL)
		{
			close(file->mPipeInfo->mWriteHandle);
			file->mPipeInfo->mWriteHandle = -1;
		}

		OUTRESULT(BfpFileResult_Ok);
	}
	else
		OUTRESULT(BfpFileResult_UnknownError);
}

BFP_EXPORT intptr BFP_CALLTYPE BfpFile_Write(BfpFile* file, const void* buffer, intptr size, int timeoutMS, BfpFileResult* outResult)
{
	int writeHandle = file->mHandle;
	if (file->mPipeInfo != NULL)
		writeHandle = file->mPipeInfo->mWriteHandle;

    intptr writeCount = ::write(writeHandle, buffer, size);
// 	if ((writeCount > 0) && (file->mIsPipe))
// 	{
// 		::fsync(file->mHandle);
// 	}

    if (writeCount < 0)
        OUTRESULT(BfpFileResult_UnknownError);
    else if (writeCount != size)
        OUTRESULT(BfpFileResult_PartialData);
    else
        OUTRESULT(BfpFileResult_Ok);
    return writeCount;
}

BFP_EXPORT intptr BFP_CALLTYPE BfpFile_Read(BfpFile* file, void* buffer, intptr size, int timeoutMS, BfpFileResult* outResult)
{
	if (file->mNonBlocking)
	{
		if (!file->mAllowTimeout)
			timeoutMS = -1;

		timeval timeout;
		timeout.tv_sec = 0;
		timeout.tv_usec = timeoutMS * 1000;

		fd_set readFDSet;
		FD_ZERO(&readFDSet);
		FD_SET(file->mHandle, &readFDSet);

		fd_set errorFDSet;
		FD_ZERO(&errorFDSet);
		FD_SET(file->mHandle, &errorFDSet);

		if (select(file->mHandle + 1, &readFDSet, NULL, &errorFDSet, (timeoutMS == -1) ? NULL : &timeout) < 0)
		{
			OUTRESULT(BfpFileResult_Timeout);
			return 0;
		}
	}

    intptr readCount = ::read(file->mHandle, buffer, size);
    if (readCount < 0)
        OUTRESULT(BfpFileResult_UnknownError);
    else if (readCount != size)
        OUTRESULT(BfpFileResult_PartialData);
    else
        OUTRESULT(BfpFileResult_Ok);
    return readCount;
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_Flush(BfpFile* file)
{
    ::fsync(file->mHandle);
}

BFP_EXPORT int64 BFP_CALLTYPE BfpFile_GetFileSize(BfpFile* file)
{
    int64 oldPos = (int64)lseek64(file->mHandle, 0, SEEK_CUR);
    int64 size = (int64)lseek64(file->mHandle, 0, SEEK_END);
    lseek64(file->mHandle, oldPos, SEEK_SET);
    return (int64)size;
}

BFP_EXPORT int64 BFP_CALLTYPE BfpFile_Seek(BfpFile* file, int64 offset, BfpFileSeekKind seekKind)
{
    int whence;
    if (seekKind == BfpFileSeekKind_Absolute)
        whence = SEEK_SET;
    else if (seekKind == BfpFileSeekKind_Relative)
        whence = SEEK_CUR;
    else
        whence = SEEK_END;
    return lseek64(file->mHandle, offset, whence);
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_Truncate(BfpFile* file, BfpFileResult* outResult)
{
    int64 curPos = (int64)lseek64(file->mHandle, 0, SEEK_CUR);
	if (ftruncate64(file->mHandle, curPos) != 0)
    {
        OUTRESULT(BfpFileResult_UnknownError);
        return;
    }
    OUTRESULT(BfpFileResult_Ok);
}

BFP_EXPORT BfpTimeStamp BFP_CALLTYPE BfpFile_GetTime_LastWrite(const char* path)
{
    struct stat statbuf = {0};
    int result = stat(path, &statbuf);
    if (result != 0)
        return 0;
    // A BfpTimeStamp is a Windows file time (100ns ticks since 1601), which is what the
    // Windows implementation and BfpFindFileData_GetTime_LastWrite return and what
    // corlib's File.GetLastWriteTime decodes. Raw st_mtime seconds decoded that way read
    // as a moment in 1601.
#ifdef BF_PLATFORM_DARWIN
    return BfpToTimeStamp(statbuf.st_mtimespec);
#else
    return BfpToTimeStamp(statbuf.st_mtim);
#endif
}

BFP_EXPORT BfpFileAttributes BFP_CALLTYPE BfpFile_GetAttributes(const char* path, BfpFileResult* outResult)
{
	struct stat fileStat = {0};
	if(lstat(path, &fileStat) < 0)
	{
		switch (errno)
		{
			case EACCES:
				OUTRESULT(BfpFileResult_AccessError);
				break;
			case ENAMETOOLONG:
				OUTRESULT(BfpFileResult_InvalidParameter);
				break;
			case ENOENT:
			case ENOTDIR:
				OUTRESULT(BfpFileResult_NotFound);
				break;
			default:
				OUTRESULT(BfpFileResult_UnknownError);
				break;
		}
		return BfpFileAttribute_None;
	}

	BfpFileAttributes attributes = BfpFileAttribute_None;
	if (S_ISDIR(fileStat.st_mode))
		attributes = (BfpFileAttributes)(attributes | BfpFileAttribute_Directory);

	if (S_ISLNK(fileStat.st_mode))
		attributes = (BfpFileAttributes)(attributes | BfpFileAttribute_SymLink);

	// WASI has no permission bits
#ifndef BF_PLATFORM_WASI
	// Check file uid, gid and determine if it is readonly for current user
	const bool userReadonly = (fileStat.st_mode & (S_IRUSR | S_IWUSR)) == S_IRUSR;
	const bool groupReadonly = (fileStat.st_mode & (S_IRGRP | S_IWGRP)) == S_IRGRP;
	const bool othersReadonly = (fileStat.st_mode & (S_IROTH | S_IWOTH)) == S_IROTH;

	const uid_t uid = geteuid();
	if (fileStat.st_uid == uid)
	{
		if (userReadonly)
			attributes = (BfpFileAttributes)(attributes | BfpFileAttribute_ReadOnly);
	}
	else
	{
		if (fileStat.st_gid == getegid())
		{
			if (groupReadonly)
				attributes = (BfpFileAttributes)(attributes | BfpFileAttribute_ReadOnly);
		}
		else
		{
			bool inGroup = false;

			gid_t groups[64];
			const int size = getgroups(0, NULL);
			gid_t* const ptr = (size > 64) ? new gid_t[size] : groups;
			if (getgroups(size, ptr) > 0)
			{
				for (int i = 0; i < size; ++i)
				{
					if (ptr[i] == fileStat.st_gid)
					{
						inGroup = true;
						break;
					}
				}
			}

			if (ptr != groups)
				delete[] ptr;

			if (inGroup)
			{
				if (groupReadonly)
					attributes = (BfpFileAttributes)(attributes | BfpFileAttribute_ReadOnly);
			}
			else
			{
				if (othersReadonly)
					attributes = (BfpFileAttributes)(attributes | BfpFileAttribute_ReadOnly);
			}
		}
	}
#endif

	const bool isBlock = (S_ISCHR(fileStat.st_mode) || S_ISBLK(fileStat.st_mode) || S_ISFIFO(fileStat.st_mode) || S_ISSOCK(fileStat.st_mode));

	if (S_ISREG(fileStat.st_mode) && (!isBlock) && (attributes == BfpFileAttribute_None))
		attributes = (BfpFileAttributes)(attributes | BfpFileAttribute_Normal);

	return attributes;
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_SetAttributes(const char* path, BfpFileAttributes attribs, BfpFileResult* outResult)
{
	struct stat fileStat = {0};
	if(stat(path, &fileStat) < 0)
	{
		switch (errno)
		{
			case EACCES:
				OUTRESULT(BfpFileResult_AccessError);
				break;
			case ENAMETOOLONG:
				OUTRESULT(BfpFileResult_InvalidParameter);
				break;
			case ENOENT:
			case ENOTDIR:
				OUTRESULT(BfpFileResult_NotFound);
				break;
			default:
				OUTRESULT(BfpFileResult_UnknownError);
				break;
		}
		return;
	}

	mode_t newMode = fileStat.st_mode;
	if ((attribs & BfpFileAttribute_ReadOnly) != 0)
	{
		newMode &= ~(S_IWUSR | S_IWGRP | S_IWOTH);
	}
	else if (fileStat.st_mode & S_IRUSR)
	{
		newMode |= S_IWUSR;
	}

	if (newMode != fileStat.st_mode)
	{
		if (chmod(path, newMode) < 0)
		{
			switch (errno)
			{
				case EACCES:
					OUTRESULT(BfpFileResult_AccessError);
					break;
				case EFAULT:
				case ENAMETOOLONG:
					OUTRESULT(BfpFileResult_InvalidParameter);
					break;
				case ENOENT:
				case ENOTDIR:
					OUTRESULT(BfpFileResult_NotFound);
					break;
				default:
					OUTRESULT(BfpFileResult_UnknownError);
			}
			return;
		}
	}

	OUTRESULT(BfpFileResult_Ok);
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_Copy(const char* oldPath, const char* newPath, BfpFileCopyKind copyKind, BfpFileResult* outResult)
{
    int fd_to, fd_from;
    char buf[4096];
    ssize_t nread;
    struct stat fromStat;
    struct stat toStat;

    fd_from = open(oldPath, O_RDONLY | O_CLOEXEC);
    if (fd_from < 0)
    {
        OUTRESULT(BfpFileResult_NotFound);
        return;
    }

    // A directory opens but can't be read, so reject it before touching the destination
    if ((fstat(fd_from, &fromStat) < 0) || (S_ISDIR(fromStat.st_mode)))
    {
        OUTRESULT(BfpFileResult_UnknownError);
        close(fd_from);
        return;
    }

    if (copyKind == BfpFileCopyKind_IfNewer)
    {
        BfpTimeStamp fromTime = BfpFile_GetTime_LastWrite(oldPath);
        BfpTimeStamp toTime = BfpFile_GetTime_LastWrite(newPath);
        if ((toTime != 0) && (toTime >= fromTime))
        {
            OUTRESULT(BfpFileResult_Ok);
            close(fd_from);
            return;
        }
    }

    int flags = O_WRONLY | O_CREAT | O_CLOEXEC;
    if (copyKind == BfpFileCopyKind_IfNotExists)
        flags |= O_EXCL;

    fd_to = open(newPath, flags, 0666);
    if (fd_to < 0)
    {
        if (errno == EEXIST)
        {
            OUTRESULT(BfpFileResult_AlreadyExists);
            goto out_error;
        }

        OUTRESULT(BfpFileResult_UnknownError);
        goto out_error;
    }

    if (fstat(fd_to, &toStat) < 0)
    {
        OUTRESULT(BfpFileResult_UnknownError);
        goto out_error;
    }

    // Copying a file onto itself leaves it as it is. That can only be checked once the destination is open, so we
    //  truncate here rather than with O_TRUNC, which would have emptied the source already
    if ((fromStat.st_dev == toStat.st_dev) && (fromStat.st_ino == toStat.st_ino))
    {
        close(fd_from);
        close(fd_to);
        OUTRESULT(BfpFileResult_Ok);
        return;
    }

    if ((S_ISREG(toStat.st_mode)) && (ftruncate(fd_to, 0) < 0))
    {
        OUTRESULT(BfpFileResult_UnknownError);
        goto out_error;
    }

    while (nread = read(fd_from, buf, sizeof buf), nread > 0)
    {
        char *out_ptr = buf;
        ssize_t nwritten;

        do {
            nwritten = write(fd_to, out_ptr, nread);

            if (nwritten >= 0)
            {
                nread -= nwritten;
                out_ptr += nwritten;
            }
            else if (errno != EINTR)
            {
                OUTRESULT(BfpFileResult_UnknownError);
                goto out_error;
            }
        } while (nread > 0);
    }

    if (nread == 0)
    {
        // Keep the source's last write time, as Windows does. IfNewer depends on it: a copy stamped with the current time
        //  looks newer than an updated source that was written before the copy was made
        if (S_ISREG(toStat.st_mode))
        {
            struct timespec times[2];
            times[0].tv_sec = 0;
            times[0].tv_nsec = UTIME_OMIT;
#ifdef BF_PLATFORM_DARWIN
            times[1] = fromStat.st_mtimespec;
#else
            times[1] = fromStat.st_mtim;
#endif
            futimens(fd_to, times);
        }

        if (close(fd_to) < 0)
        {
            fd_to = -1;
            OUTRESULT(BfpFileResult_UnknownError);
            goto out_error;
        }
        close(fd_from);

        /* Success! */
        OUTRESULT(BfpFileResult_Ok);
        return;
    }

    // The read failed
    OUTRESULT(BfpFileResult_UnknownError);

out_error:
    close(fd_from);
    if (fd_to >= 0)
        close(fd_to);
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_Rename(const char* oldPath, const char* newPath, BfpFileResult* outResult)
{
	if (rename(oldPath, newPath) != 0)
	{
		switch (errno)
		{
			case EACCES:
				OUTRESULT(BfpFileResult_AccessError);
				break;
			case ENOENT:
				OUTRESULT(BfpFileResult_NotFound);
				break;

			case ENOTEMPTY:
			case EEXIST:
			case EISDIR:
				OUTRESULT(BfpFileResult_AlreadyExists);
				break;

			case EFAULT:
			case EINVAL:
			case ELOOP:
			case ENAMETOOLONG:
				OUTRESULT(BfpFileResult_InvalidParameter);
				break;

			default:
				OUTRESULT(BfpFileResult_UnknownError);
		}
		return;
	}
	OUTRESULT(BfpFileResult_Ok);
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_Delete(const char* path, BfpFileResult* outResult)
{
    if (remove(path) != 0)
    {
        switch (errno)
        {
        case ENOENT:
            OUTRESULT(BfpFileResult_NotFound);
            break;
        default:
            OUTRESULT(BfpFileResult_UnknownError);
            break;
        }
    }
    else
        OUTRESULT(BfpFileResult_Ok);
}

BFP_EXPORT bool BFP_CALLTYPE BfpFile_Exists(const char* path)
{
    struct stat statbuf = {0};
    int result = stat(path, &statbuf);
    if (result != 0)
        return false;
    return !S_ISDIR(statbuf.st_mode);
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_GetTempPath(char* outPath, int* inOutPathSize, BfpFileResult* outResult)
{
	String tempPath;

	constexpr const char* ENV_VARS[] = {"TMPDIR", "TMP", "TEMP", "TEMPDIR"};
	for (auto varName : ENV_VARS)
	{
		const char* env = getenv(varName);
		if (!env)
			continue;

		if ((env[0] != '\0') && (strlen(env) <= (PATH_MAX - 1)))
		{
			tempPath.Append(env);
			break;
		}

	}

	if (tempPath.IsEmpty())
	{
#if defined(__APPLE__)
		/* Per-user /var/folders/xx/.../T/ -- what NSTemporaryDirectory()
		   returns. Can legitimately fail inside a sandbox. */
		char raw[PATH_MAX];
		size_t got = confstr(_CS_DARWIN_USER_TEMP_DIR, raw, sizeof(raw));
		if (got > 0 && got <= sizeof(raw))
			tempPath.Append(raw, got - 1);

#elif defined(__ANDROID__)
		// Only works for adb-pushed binaries, command-line tools, and root contexts
		// but TMPDIR should be set for other apps
		tempPath = "/data/local/tmp";
#endif
	}

	if (tempPath.IsEmpty())
		tempPath = "/tmp";

	String resultPath;
	if (!tempPath.StartsWith('/'))
	{
		char* cwdPtr = getcwd(NULL, 0);
		if (cwdPtr)
		{
			String cwdPath = String::MakeRef(cwdPtr);
			resultPath = GetAbsPath(tempPath, cwdPath);
			free(cwdPtr);
		}
		else
		{
			resultPath = tempPath;
		}
	}
	else
	{
		resultPath = GetAbsPath(tempPath, "/");
	}

	// Append / so it matches windows
	if (!resultPath.EndsWith('/'))
		resultPath.Append('/');

	TryStringOut(resultPath, outPath, inOutPathSize, (BfpResult*)outResult);
}

static const char cHash64bToChar[] = { 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p',
    'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z', 'A', 'B', 'C', 'D', 'E', 'F',
    'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V',
    'W', 'X', 'Y', 'Z', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '_' };
static void HashEncode64(StringImpl& outStr, uint64 val)
{
    for (int i = 0; i < 10; i++)
    {
        int charIdx = (int)((val >> (i * 6)) & 0x3F) - 1;
        if (charIdx != -1)
            outStr.Append(cHash64bToChar[charIdx]);
    }
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_GetTempFileName(char* outName, int* inOutNameSize, BfpFileResult* outResult)
{
    static uint32 uniqueIdx = 0;
    BfpSystem_InterlockedExchangeAdd32(&uniqueIdx, 1);

    Beefy::HashContext ctx;
    ctx.Mixin(uniqueIdx);
#ifdef BF_PLATFORM_WASI
    // WASI has no process ID
    uint64 entropy = 0;
    getentropy(&entropy, sizeof(entropy));
    ctx.Mixin(entropy);
#else
    ctx.Mixin(getpid());
#endif
    ctx.Mixin(Beefy::BFGetTickCountMicro());

    uint64 hash = ctx.Finish64();

	char buffer[PATH_MAX];
	int32 size = sizeof(buffer);
	BfpFileResult result;
	BfpFile_GetTempPath(buffer, &size, &result);
    String str(buffer, size-1);
	str.Append("bftmp_");
    HashEncode64(str, hash);

    TryStringOut(str, outName, inOutNameSize, (BfpResult*)outResult);
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_GetFullPath(const char* inPath, char* outPath, int* inOutPathSize, BfpFileResult* outResult)
{
    String str;

    if (inPath[0] == '/')
    {
        str = GetAbsPath(inPath, "/");
    }
    else
    {
        char* cwdPtr = getcwd(NULL, 0);
        Beefy::String cwdPath = cwdPtr;
        free(cwdPtr);
        str = GetAbsPath(inPath, cwdPath);
    }
    TryStringOut(str, outPath, inOutPathSize, (BfpResult*)outResult);
}

BFP_EXPORT void BFP_CALLTYPE BfpFile_GetActualPath(const char* inPathC, char* outPathC, int* inOutPathSize, BfpFileResult* outResult)
{
    String inPath = inPathC;
    String outPath;

    // Check for '/../' backtracking - handle those first
    {
        int i = 0;
        int32 lastComponentStart = -1;

        while (i < inPath.mLength)
        {
            // Skip until path separator
            while ((i < inPath.mLength) && (inPath[i] != DIR_SEP_CHAR) && (inPath[i] != DIR_SEP_CHAR_ALT))
                ++i;

            if (lastComponentStart != -1)
            {
                if ((i - lastComponentStart == 2) && (inPath[lastComponentStart] == '.') && (inPath[lastComponentStart + 1] == '.'))
                {
                    // Backtrack
                    while ((lastComponentStart > 0) &&
                        ((inPath[lastComponentStart - 1] == DIR_SEP_CHAR) || (inPath[lastComponentStart - 1] == DIR_SEP_CHAR_ALT)))
                        lastComponentStart--;
                    while ((lastComponentStart > 0) && (inPath[lastComponentStart - 1] != DIR_SEP_CHAR) && (inPath[lastComponentStart - 1] != DIR_SEP_CHAR_ALT))
                        lastComponentStart--;
                    inPath.Remove(lastComponentStart, i - lastComponentStart + 1);
                    i = lastComponentStart;
                    continue;
                }
                else if ((i - lastComponentStart == 1) && (inPath[lastComponentStart] == '.'))
                {
                    inPath.Remove(lastComponentStart, i - lastComponentStart + 1);
                    i = lastComponentStart;
                    continue;
                }
            }

            ++i;
            // Ignore multiple slashes in a row
            while ((i < inPath.mLength) && ((inPath[i] == DIR_SEP_CHAR) || (inPath[i] == DIR_SEP_CHAR_ALT)))
                ++i;

            lastComponentStart = i;
        }
    }

    int32 i = 0;
    int length = (int)inPath.length();

    if (length >= 1)
    {
        // Handle root paths starting with '/' or '\'
        if ((inPath[0] == DIR_SEP_CHAR) || (inPath[0] == DIR_SEP_CHAR_ALT))
        {
            i++; // start after initial slash
            outPath.Append(DIR_SEP_CHAR);
        }
        else
        {
            // Relative path - prepend current working directory
            char cwd[PATH_MAX];
            if (getcwd(cwd, PATH_MAX) != NULL)
            {
                outPath.Append(cwd);
                if (outPath[outPath.length() - 1] != DIR_SEP_CHAR)
                    outPath.Append(DIR_SEP_CHAR);
            }
        }
    }

    int32 lastComponentStart = i;
    bool addSeparator = false;
    String subName;

    while (i < length)
    {
        // skip until path separator
        while ((i < length) && (inPath[i] != DIR_SEP_CHAR) && (inPath[i] != DIR_SEP_CHAR_ALT))
            ++i;

        if (addSeparator)
            outPath.Append(DIR_SEP_CHAR);

        subName.Clear();
        subName = inPath.Substring(0, i);
        for (int j = 0; j < (int)subName.length(); j++)
            if (subName[j] == DIR_SEP_CHAR_ALT)
                subName[j] = DIR_SEP_CHAR;

        String parentPath;
        String componentName;
        int32 lastSep = subName.LastIndexOf(DIR_SEP_CHAR);

        if (lastSep != -1)
        {
            parentPath = subName.Substring(0, lastSep);
            if (parentPath.length() == 0)
                parentPath = "/";
            componentName = subName.Substring(lastSep + 1);
        }
        else
        {
            parentPath = ".";
            componentName = subName;
        }

        bool found = false;
        DIR* dir = opendir(parentPath.c_str());
        if (dir != NULL)
        {
            struct dirent* entry = NULL;
            while ((entry = readdir(dir)) != NULL)
            {
                // Linux is case-sensitive, but we do a case-insensitive comparison
                // to help find the correct case for the file
                if (strcasecmp(entry->d_name, componentName.c_str()) == 0)
                {
                    outPath.Append(entry->d_name);
                    found = true;
                    break;
                }
            }
            closedir(dir);
        }

        if (!found)
        {
            // If not found, use the original component name
            outPath.Append(inPath.Substring(lastComponentStart, i - lastComponentStart));
        }

        ++i;
        // Ignore multiple slashes in a row
        while ((i < length) && ((inPath[i] == DIR_SEP_CHAR) || (inPath[i] == DIR_SEP_CHAR_ALT)))
            ++i;

        lastComponentStart = i;
        addSeparator = true;
    }

    TryStringOut(outPath, outPathC, inOutPathSize, (BfpResult*)outResult);
}

// BfpFindFileData

struct BfpFindFileData
{
    BfpFindFileFlags mFlags;
    DIR* mDirStruct;
    Beefy::String mWildcard;
    Beefy::String mDirPath;

    dirent* mDirEnt;
    bool mHasStat;
    struct stat mStat;
};

BFP_EXPORT BfpFindFileData* BFP_CALLTYPE BfpFindFileData_FindFirstFile(const char* path, BfpFindFileFlags flags, BfpFileResult* outResult)
{
    Beefy::String findStr = path;
    Beefy::String wildcard;

    int lastSlashPos = std::max((int)findStr.LastIndexOf('/'), (int)findStr.LastIndexOf('\\'));
    if (lastSlashPos != -1)
    {
        wildcard = findStr.Substring(lastSlashPos + 1);
        findStr = findStr.Substring(0, lastSlashPos);
    }
    if (wildcard == "*.*")
        wildcard = "*";

    DIR* dir = opendir(findStr.c_str());
    if (dir == NULL)
    {
        OUTRESULT(BfpFileResult_NotFound);
        return NULL;
    }

    BfpFindFileData* findData = new BfpFindFileData();
    findData->mFlags = flags;
    findData->mDirPath = findStr;
    findData->mDirStruct = dir;
    findData->mWildcard = wildcard;
    findData->mHasStat = false;
    findData->mDirEnt = NULL;

    if (!BfpFindFileData_FindNextFile(findData))
    {
        OUTRESULT(BfpFileResult_NoResults);
        closedir(findData->mDirStruct);
        delete findData;
        return NULL;
    }

    OUTRESULT(BfpFileResult_Ok);
    return findData;
}

static void GetStat(BfpFindFileData* findData)
{
    if (findData->mHasStat)
        return;

    Beefy::String filePath = findData->mDirPath + "/" + findData->mDirEnt->d_name;

    findData->mStat = { 0 };
    int result = stat(filePath.c_str(), &findData->mStat);

    findData->mHasStat = true;
}

static bool BfpFindFileData_CheckFilter(BfpFindFileData* findData)
{
    bool isDir = false;
    if (findData->mDirEnt->d_type == DT_DIR)
        isDir = true;
    if (findData->mDirEnt->d_type == DT_LNK)
    {
        GetStat(findData);
        isDir = S_ISDIR(findData->mStat.st_mode);
    }

    if (isDir)
    {
        if ((findData->mFlags & BfpFindFileFlag_Directories) == 0)
            return false;

        if ((strcmp(findData->mDirEnt->d_name, ".") == 0) || (strcmp(findData->mDirEnt->d_name, "..") == 0))
            return false;
    }
    else
    {
        if ((findData->mFlags & BfpFindFileFlag_Files) == 0)
            return false;
    }

    if (!wc_match(findData->mWildcard.c_str(), findData->mDirEnt->d_name))
        return false;

    return true;
}

BFP_EXPORT bool BFP_CALLTYPE BfpFindFileData_FindNextFile(BfpFindFileData* findData)
{
    while (true)
    {
        findData->mHasStat = false;
        findData->mDirEnt = readdir(findData->mDirStruct);
        if (findData->mDirEnt == NULL)
            return false;

        if (BfpFindFileData_CheckFilter(findData))
            break;
    }

    return true;
}

BFP_EXPORT void BFP_CALLTYPE BfpFindFileData_GetFileName(BfpFindFileData* findData, char* outName, int* inOutNameSize, BfpFileResult* outResult)
{
    Beefy::String name = findData->mDirEnt->d_name;
    TryStringOut(name, outName, inOutNameSize, (BfpResult*)outResult);
}

BFP_EXPORT BfpTimeStamp BFP_CALLTYPE BfpFindFileData_GetTime_LastWrite(BfpFindFileData* findData)
{
    GetStat(findData);
#ifdef BF_PLATFORM_DARWIN
    return BfpToTimeStamp(findData->mStat.st_mtimespec);
#else
    return BfpToTimeStamp(findData->mStat.st_mtim);
#endif
}

BFP_EXPORT BfpTimeStamp BFP_CALLTYPE BfpFindFileData_GetTime_Created(BfpFindFileData* findData)
{
    GetStat(findData);
#ifdef BF_PLATFORM_DARWIN
    return BfpToTimeStamp(findData->mStat.st_ctimespec);
#else
    return BfpToTimeStamp(findData->mStat.st_ctim);
#endif
}

BFP_EXPORT BfpTimeStamp BFP_CALLTYPE BfpFindFileData_GetTime_Access(BfpFindFileData* findData)
{
    GetStat(findData);
#ifdef BF_PLATFORM_DARWIN
    return BfpToTimeStamp(findData->mStat.st_atimespec);
#else
    return BfpToTimeStamp(findData->mStat.st_atim);
#endif
}

BFP_EXPORT BfpFileAttributes BFP_CALLTYPE BfpFindFileData_GetFileAttributes(BfpFindFileData* findData)
{
	GetStat(findData);
    BfpFileAttributes flags = BfpFileAttribute_None;
    if (S_ISDIR(findData->mStat.st_mode))
        flags = (BfpFileAttributes)(flags | BfpFileAttribute_Directory);
    if (S_ISREG(findData->mStat.st_mode))
        flags = (BfpFileAttributes)(flags | BfpFileAttribute_Normal);
    else if (!S_ISLNK(findData->mStat.st_mode))
        flags = (BfpFileAttributes)(flags | BfpFileAttribute_Device);
#ifndef BF_PLATFORM_WASI // No permission bits
    if ((findData->mStat.st_mode & S_IRUSR) == 0)
        flags = (BfpFileAttributes)(flags | BfpFileAttribute_ReadOnly);
#endif
    return flags;
}

BFP_EXPORT int64 BFP_CALLTYPE BfpFindFileData_GetFileSize(BfpFindFileData* findData)
{
    return (int64)findData->mStat.st_size;
}

BFP_EXPORT void BFP_CALLTYPE BfpFindFileData_Release(BfpFindFileData* findData)
{
    closedir(findData->mDirStruct);
    delete findData;
}

BFP_EXPORT int BFP_CALLTYPE BfpStack_CaptureBackTrace(int framesToSkip, intptr* outFrames, int wantFrameCount)
{
    //
    return 0;
}

BFP_EXPORT void BFP_CALLTYPE BfpOutput_DebugString(const char* str)
{
    BFP_PRINTF("%s", str);
    fflush(stdout);
}

//////////////////////////////////////////////////////////////////////////

void Beefy::BFFatalError(const StringImpl& message, const StringImpl& file, int line)
{
	String error;
    error += "ERROR: ";
	error += message;
	error += " in ";
	error += file;
	error += StrFormat(" line %d", line);
	BfpSystem_FatalError(error.c_str(), "FATAL ERROR");
}
