#include "Common.h"
#include "BFPlatform.h"

// The POSIX implementation over wasi-libc, for all WASI 0.1 has
#include "../posix/PosixCommon.cpp"

// What PosixCommon.cpp leaves out for WASI. The program's thread is the only one: synchronization succeeds at once,
//  and starting a process, thread or library fails

// BfpProcess

struct BfpProcess
{
	int mProcessId;
	String mImageName;
};

// WASI has no process IDs
#define BFP_WASI_PROCESS_ID 1

BFP_EXPORT intptr BFP_CALLTYPE BfpProcess_GetCurrentId()
{
	return BFP_WASI_PROCESS_ID;
}

BFP_EXPORT bool BFP_CALLTYPE BfpProcess_IsRemoteMachine(const char* machineName)
{
	return false;
}

BFP_EXPORT BfpProcess* BFP_CALLTYPE BfpProcess_GetById(const char* machineName, int processId, BfpProcessResult* outResult)
{
	OUTRESULT(BfpProcessResult_NotFound);
	return NULL;
}

BFP_EXPORT void BFP_CALLTYPE BfpProcess_Enumerate(const char* machineName, BfpProcess** outProcesses, int* inOutProcessesSize, BfpProcessResult* outResult)
{
	*inOutProcessesSize = 0;
	OUTRESULT(BfpProcessResult_UnknownError);
}

BFP_EXPORT void BFP_CALLTYPE BfpProcess_Release(BfpProcess* process)
{
	delete process;
}

BFP_EXPORT bool BFP_CALLTYPE BfpProcess_WaitFor(BfpProcess* process, int waitMS, int* outExitCode, BfpProcessResult* outResult)
{
	OUTRESULT(BfpProcessResult_NotFound);
	return true;
}

BFP_EXPORT void BFP_CALLTYPE BfpProcess_GetMainWindowTitle(BfpProcess* process, char* outTitle, int* inOutTitleSize, BfpProcessResult* outResult)
{
	String title;
	TryStringOut(title, outTitle, inOutTitleSize, (BfpResult*)outResult);
}

BFP_EXPORT void BFP_CALLTYPE BfpProcess_GetProcessName(BfpProcess* process, char* outName, int* inOutNameSize, BfpProcessResult* outResult)
{
	TryStringOut(process->mImageName, outName, inOutNameSize, (BfpResult*)outResult);
}

BFP_EXPORT int BFP_CALLTYPE BfpProcess_GetProcessId(BfpProcess* process)
{
	return process->mProcessId;
}

// BfpSpawn - creating one always fails

struct BfpSpawn
{
};

BFP_EXPORT BfpSpawn* BFP_CALLTYPE BfpSpawn_Create(const char* inTargetPath, const char* args, const char* workingDir, const char* env, BfpSpawnFlags flags, BfpSpawnResult* outResult)
{
	OUTRESULT(BfpSpawnResult_UnknownError);
	return NULL;
}

BFP_EXPORT void BFP_CALLTYPE BfpSpawn_Release(BfpSpawn* spawn)
{
	delete spawn;
}

BFP_EXPORT void BFP_CALLTYPE BfpSpawn_Kill(BfpSpawn* spawn, int exitCode, BfpKillFlags killFlags, BfpSpawnResult* outResult)
{
	OUTRESULT(BfpSpawnResult_UnknownError);
}

BFP_EXPORT bool BFP_CALLTYPE BfpSpawn_WaitFor(BfpSpawn* spawn, int waitMS, int* outExitCode, BfpSpawnResult* outResult)
{
	OUTRESULT(BfpSpawnResult_UnknownError);
	return false;
}

BFP_EXPORT void BFP_CALLTYPE BfpSpawn_GetStdHandles(BfpSpawn* spawn, BfpFile** outStdIn, BfpFile** outStdOut, BfpFile** outStdErr)
{
	if (outStdIn != NULL)
		*outStdIn = NULL;
	if (outStdOut != NULL)
		*outStdOut = NULL;
	if (outStdErr != NULL)
		*outStdErr = NULL;
}

BFP_EXPORT int BFP_CALLTYPE BfpSpawn_GetProcessId(BfpSpawn* spawn)
{
	return 0;
}

// BfpFileWatcher - WASI has no change notifications

BFP_EXPORT BfpFileWatcher* BFP_CALLTYPE BfpFileWatcher_WatchDirectory(const char* path, BfpDirectoryChangeFunc callback, BfpFileWatcherFlags flags, void* userData, BfpFileResult* outResult)
{
	OUTRESULT(BfpFileResult_UnknownError);
	return NULL;
}

BFP_EXPORT void BFP_CALLTYPE BfpFileWatcher_Release(BfpFileWatcher* fileWatcher)
{
}

// BfpThread - creating one fails

struct BfpThread
{
	BfpThreadPriority mPriority;
	String mName;
};

static BfpThread gWasiThread = { BfpThreadPriority_Normal };

// Nonzero, so it can't be mistaken for 'no thread'
#define BFP_WASI_THREAD_ID 1

BFP_EXPORT BfpThread* BFP_CALLTYPE BfpThread_Create(BfpThreadStartProc startProc, void* threadParam, intptr stackSize, BfpThreadCreateFlags flags, BfpThreadId* outThreadId)
{
	// WASI 0.1 has no threads: fail rather than leave the thread's work undone
	BF_FATAL("Threads are not supported on WASI 0.1 (wasm32-wasip1): cannot create a thread");
	if (outThreadId != NULL)
		*outThreadId = 0;
	return NULL;
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_Release(BfpThread* thread)
{
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_SetName(BfpThread* thread, const char* name, BfpThreadResult* outResult)
{
	if ((thread != NULL) && (thread != &gWasiThread))
	{
		OUTRESULT(BfpThreadResult_UnknownError);
		return;
	}
	gWasiThread.mName = name;
	OUTRESULT(BfpThreadResult_Ok);
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_GetName(BfpThread* thread, char* outName, int* inOutNameSize, BfpThreadResult* outResult)
{
	String name;
	if ((thread == NULL) || (thread == &gWasiThread))
		name = gWasiThread.mName;
	TryStringOut(name, outName, inOutNameSize, (BfpResult*)outResult);
}

BFP_EXPORT BfpThread* BFP_CALLTYPE BfpThread_GetCurrent()
{
	return &gWasiThread;
}

BFP_EXPORT BfpThreadId BFP_CALLTYPE BfpThread_GetCurrentId()
{
	return BFP_WASI_THREAD_ID;
}

BFP_EXPORT bool BFP_CALLTYPE BfpThread_WaitFor(BfpThread* thread, int waitMS)
{
	// The only thread can't see itself finish; NULL is a thread that never started
	return thread != &gWasiThread;
}

BFP_EXPORT BfpThreadPriority BFP_CALLTYPE BfpThread_GetPriority(BfpThread* thread, BfpThreadResult* outResult)
{
	OUTRESULT(BfpThreadResult_Ok);
	if (thread == NULL)
		return BfpThreadPriority_Normal;
	return thread->mPriority;
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_SetPriority(BfpThread* thread, BfpThreadPriority threadPriority, BfpThreadResult* outResult)
{
	if (thread != NULL)
		thread->mPriority = threadPriority;
	OUTRESULT(BfpThreadResult_Ok);
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_Suspend(BfpThread* thread, BfpThreadResult* outResult)
{
	OUTRESULT(BfpThreadResult_NotSupported);
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_Resume(BfpThread* thread, BfpThreadResult* outResult)
{
	OUTRESULT(BfpThreadResult_NotSupported);
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_GetIntRegisters(BfpThread* thread, intptr* outStackPtr, intptr* outIntRegs, int* inOutIntRegCount, BfpThreadResult* outResult)
{
	OUTRESULT(BfpThreadResult_NotSupported);
}

BFP_EXPORT void BFP_CALLTYPE BfpThread_Sleep(int sleepMS)
{
	// A negative sleep is infinite, as on Windows
	timespec duration;
	duration.tv_sec = (sleepMS < 0) ? 0x7FFFFFFF : (sleepMS / 1000);
	duration.tv_nsec = (sleepMS < 0) ? 0 : ((sleepMS % 1000) * 1000000);
	do
	{
		while ((nanosleep(&duration, &duration) != 0) && (errno == EINTR)) {}
	}
	while (sleepMS < 0);
}

BFP_EXPORT bool BFP_CALLTYPE BfpThread_Yield()
{
	return sched_yield() == 0;
}

// BfpThreadInfo

struct BfpThreadInfo
{
};

// From wasm-ld: the stack grows down from __stack_high
extern "C" char __stack_low;
extern "C" char __stack_high;

BFP_EXPORT BfpThreadInfo* BFP_CALLTYPE BfpThreadInfo_Create()
{
	return new BfpThreadInfo();
}

BFP_EXPORT void BFP_CALLTYPE BfpThreadInfo_Release(BfpThreadInfo* threadInfo)
{
	delete threadInfo;
}

BFP_EXPORT void BFP_CALLTYPE BfpThreadInfo_GetStackInfo(BfpThreadInfo* threadInfo, intptr* outStackBase, int* outStackLimit, BfpThreadInfoFlags flags, BfpThreadResult* outResult)
{
	*outStackBase = (intptr)&__stack_high;
	*outStackLimit = (int)(&__stack_high - &__stack_low);
	OUTRESULT(BfpThreadResult_Ok);
}

// BfpCritSect - with one thread, entering always succeeds

struct BfpCritSect
{
	int32 mLockCount;
};

BFP_EXPORT BfpCritSect* BFP_CALLTYPE BfpCritSect_Create()
{
	BfpCritSect* critSect = new BfpCritSect();
	critSect->mLockCount = 0;
	return critSect;
}

BFP_EXPORT void BFP_CALLTYPE BfpCritSect_Release(BfpCritSect* critSect)
{
	delete critSect;
}

BFP_EXPORT void BFP_CALLTYPE BfpCritSect_Enter(BfpCritSect* critSect)
{
	critSect->mLockCount++;
}

BFP_EXPORT bool BFP_CALLTYPE BfpCritSect_TryEnter(BfpCritSect* critSect, int waitMS)
{
	critSect->mLockCount++;
	return true;
}

BFP_EXPORT void BFP_CALLTYPE BfpCritSect_Leave(BfpCritSect* critSect)
{
	BF_ASSERT(critSect->mLockCount > 0);
	critSect->mLockCount--;
}

// BfpTLS - one value per slot. The exit proc never runs, as for the POSIX main thread

struct BfpTLS
{
	void* mValue;
};

BFP_EXPORT BfpTLS* BFP_CALLTYPE BfpTLS_Create(BfpTLSProc exitProc)
{
	BfpTLS* tls = new BfpTLS();
	tls->mValue = NULL;
	return tls;
}

BFP_EXPORT void BFP_CALLTYPE BfpTLS_Release(BfpTLS* tls)
{
	delete tls;
}

BFP_EXPORT void BFP_CALLTYPE BfpTLS_SetValue(BfpTLS* tls, void* value)
{
	tls->mValue = value;
}

BFP_EXPORT void* BFP_CALLTYPE BfpTLS_GetValue(BfpTLS* tls)
{
	return tls->mValue;
}

// BfpEvent

struct BfpEvent
{
	bool mSet;
	bool mManualReset;
};

BFP_EXPORT BfpEvent* BFP_CALLTYPE BfpEvent_Create(BfpEventFlags flags)
{
	BfpEvent* event = new BfpEvent();
	event->mSet = (flags & (BfpEventFlag_InitiallySet_Auto | BfpEventFlag_InitiallySet_Manual)) != 0;
	event->mManualReset = (flags & BfpEventFlag_InitiallySet_Manual) != 0;
	return event;
}

BFP_EXPORT void BFP_CALLTYPE BfpEvent_Release(BfpEvent* event)
{
	delete event;
}

BFP_EXPORT void BFP_CALLTYPE BfpEvent_Set(BfpEvent* event, bool requireManualReset)
{
	event->mSet = true;
	if (requireManualReset)
		event->mManualReset = true;
}

BFP_EXPORT void BFP_CALLTYPE BfpEvent_Reset(BfpEvent* event, BfpEventResult* outResult)
{
	event->mSet = false;
	event->mManualReset = false;
	OUTRESULT(BfpEventResult_Ok);
}

BFP_EXPORT bool BFP_CALLTYPE BfpEvent_WaitFor(BfpEvent* event, int waitMS)
{
	if (!event->mSet)
	{
		// Nothing else can set it: a timed wait sleeps out its timeout and an infinite one fails at once
		if (waitMS > 0)
			BfpThread_Sleep(waitMS);
		return false;
	}

	if (!event->mManualReset)
		event->mSet = false;
	return true;
}

// BfpDynLib - modules are linked statically

BFP_EXPORT BfpDynLib* BFP_CALLTYPE BfpDynLib_Load(const char* fileName)
{
	return NULL;
}

BFP_EXPORT void BFP_CALLTYPE BfpDynLib_Release(BfpDynLib* lib)
{
}

BFP_EXPORT void BFP_CALLTYPE BfpDynLib_GetFilePath(BfpDynLib* lib, char* outPath, int* inOutPathSize, BfpLibResult* outResult)
{
	OUTRESULT(BfpLibResult_UnknownError);
}

BFP_EXPORT void* BFP_CALLTYPE BfpDynLib_GetProcAddress(BfpDynLib* lib, const char* name)
{
	return NULL;
}
