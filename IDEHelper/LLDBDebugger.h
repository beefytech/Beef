#pragma once

#if !defined BF_DBG_64 && !defined BF_DBG_32
#define BF_DBG_64
#endif

#include "BFPlatform.h"

#if defined BF_DBG_64 && defined BF_PLATFORM_WINDOWS
// Set LLDB_ENABLED below to test LLDB debugger on Windows
//#define LLDB_ENABLED
#endif

#include "Debugger.h"

#ifdef LLDB_ENABLED
#pragma warning(disable:4251)
#include "lldb/API/LLDB.h"
#include "DbgTargetHost.h"
#include <atomic>

NS_BF_BEGIN

enum LLDBLaunchMode
{
	LLDBLaunchMode_Local,
	LLDBLaunchMode_Remote,  // GDB RSP over TCP (compatible with OpenOCD, lldb-server --gdbserver)
	LLDBLaunchMode_Attach
};

class LLDBBreakpoint : public Breakpoint
{
public:
	String mBeefCondition;                          // evaluated with Beef's rules when hit
	String mBeefLogging;                             // a logging breakpoint's text
	bool mBreakAfterLogging = false;
	lldb::SBBreakpoint mLLDBBreakpoint;
	Array<lldb::SBBreakpoint> mVersionBreakpoints;   // bindings in older hot compiles (HotBindBreakpoint)
	Array<lldb::SBBreakpoint> mAddressBreakpoints;   // DebugTarget's binding, while mLLDBBreakpoint stays disabled
	Array<uintptr> mAddresses;
	bool mHostDisabled = false;
	uintptr mResolvedAddr;
	Array<int> mWatchpointIds;                       // for a memory breakpoint: its LLDB watchpoints
	int mMemoryBreakpointSize;

	LLDBBreakpoint() : mResolvedAddr(0), mMemoryBreakpointSize(0) {}

	virtual uintptr GetAddr() override { return mResolvedAddr; }
	virtual bool IsMemoryBreakpointBound() override { return !mWatchpointIds.IsEmpty(); }
};

// An evaluation that calls into the program, run on its own thread (see LLDBDebugger::Evaluate)
class LLDBPendingEval
{
public:
	String mExpr;
	DwEvalExpressionFlags mFlags;
	lldb::SBFrame mFrame;
	lldb::tid_t mThreadId;
	String mResult;
	std::atomic<bool> mDone;
	bool mCanceled;
	int mIdleTicks;
	BfpThread* mThread;
	std::atomic<BfpThreadId> mWorkerThreadId; // set by the worker itself, before it touches the target

	LLDBPendingEval()
	{
		mFlags = DwEvalExpressionFlag_None;
		mThreadId = 0;
		mDone = false;
		mCanceled = false;
		mIdleTicks = 0;
		mThread = NULL;
		mWorkerThreadId = 0;
	}
};

struct LLDBHotObject;
struct LLDBFormatInfo;

class LLDBDebugger : public NS_BF_DBG::DbgTargetHost
{
public:
	lldb::SBDebugger mLLDBDebugger;
	lldb::SBTarget mLLDBTarget;
	lldb::SBProcess mLLDBProcess;

	// Inlined frames included; mCallStack holds the concrete ones
	Array<lldb::SBFrame> mLLDBFrames;
	bool mCallStackDirty;
	bool mHostFramesLive;
	CPURegisters mSavedRegisters;
	bool mHasSavedRegisters;
	Array<int> mHostFrameMap;
	Array<int> mHostFrameGroupStart;                // per concrete frame: the index in mLLDBFrames of its innermost inlined frame

	Dictionary<String, addr_target> mHostModuleBases;
	NS_BF_DBG::DbgModule* mHostThreadLocalsModule;
	Dictionary<String, NS_BF_DBG::DbgVariable*> mHostThreadLocals;
	HashSet<String> mHostUnsupportedNames;
	int mHostUnsupportedCount;
	Dictionary<String, int> mHostUnsupportedCounts;

	// BEEF_DBG_SHADOW
	bool mShadowEnabled;
	String mShadowReportPath;
	Dictionary<String, int> mShadowQueryCounts;
	Dictionary<String, int> mShadowMismatchCounts;
	Array<String> mShadowMismatchLines;
	int mShadowExtraCount;

	// Breakpoints
	Array<LLDBBreakpoint*> mBreakpoints;
	Dictionary<int, LLDBBreakpoint*> mBreakpointIdMap;     // LLDB break_id → our bp
	Dictionary<int, LLDBBreakpoint*> mWatchpointIdMap;     // LLDB watch_id → our memory bp
	Dictionary<uintptr, LLDBBreakpoint*> mBreakpointAddrMap; // load addr → our bp
	Breakpoint* mActiveBreakpoint;                         // bp we stopped at

	// Stack frame indices
	int mBreakStackFrameIdx;

	int mProcessId;
	bool mDidAttach;
	BfDbgAttachFlags mAttachFlags;
	bool mNeedBreakpointRebind;  // true after launch until first stop event

	// The user step in progress, for step filtering (see ContinueStep)
	enum StepKind
	{
		StepKind_None,
		StepKind_Into,
		StepKind_Over,
		StepKind_Out
	};
	StepKind mStepKind;
	enum StepCall
	{
		StepCall_Into,
		StepCall_Over,
		StepCall_Out
	};
	StepCall mStepIssueCall;
	bool mStepUnfiltered;
	lldb::SBBreakpoint mStepSpecificBreakpoint;
	bool mStepOutThenInto;
	bool mStepOutFinishedLine;
	int mStepStartLine;                              // where the current step began
	String mStepStartFile;
	int mStepContinueCount;
	uint64 mStepIssuePC;
	uint64 mStepIssueSP;
	int mStepNoInfoTries;                            // instruction steps taken through code without line info
	uint64 mStepStartFunctionAddr;
	Dictionary<String, bool> mHasStatementLinesCache;

	// The evaluation in progress (see Evaluate)
	lldb::SBExpressionOptions mEvalOptions;
	bool mEvalAllowCalls;
	bool mEvalAllowProperties;
	bool mEvalProbeCalls;            // a call isn't made but noted in mEvalWantsCall, so the evaluation can move to a pending one
	bool mEvalWantsCall;
	bool mEvalInPendingThread;
	String mEvalError;               // why a path failed (a property getter or indexer)
	LLDBPendingEval* mPendingEval;   // running, or finished with its result not yet collected

	// Exception info (populated when RunState_Exception is set)
	uint64 mExceptionAddress;
	uint32 mExceptionCode;
	String mExceptionDescription;

	// Stored launch parameters — set by OpenFile, consumed by the launch thread
	String mLaunchPath;
	String mTargetPath;                              // the program the IDE built - an executable, or a shared library a host loads
	String mLaunchArgs;
	String mWorkingDir;
	Array<uint8> mEnvBlock;
	DbgOpenFileFlags mOpenFileFlags;
	bool mHotSwapEnabled;

	// Remote debugging
	LLDBLaunchMode mLaunchMode;
	String mRemoteHost;            // "host:port" for LLDBLaunchMode_Remote
	bool mUseHardwareBreakpoints;  // when true, require-hardware-breakpoint setting is applied

	// Background launch thread
	BfpThread* mLaunchThread;

	// Target stdout/stderr, which LLDB captures through a pty. With DbgOpenFileFlag_RedirectStd*
	// it's forwarded to FIFOs whose read ends are handed to the IDE via GetStdHandles; otherwise
	// it's echoed to our own stdout/stderr.
	int mStdOutPipeWrite;
	int mStdErrPipeWrite;
	BfpFile* mStdOutPipeRead;    // Not yet claimed by GetStdHandles
	BfpFile* mStdErrPipeRead;
	String mStdOutPending;       // Data the pipe wasn't ready to accept yet
	String mStdErrPending;
	int mTerminalFd;              // the IDE's terminal, while the target is its foreground process group
	int mTerminalPrevForeground;

	// Hot swap
	struct HotSymbol
	{
		uint64 mAddr;      // For a thread-local variable, its offset in the executable's TLS block
		uint64 mSize;
		bool mIsCode;
		bool mIsTLS;
	};

	enum HotDataFixupKind
	{
		HotDataFixupKind_None,
		HotDataFixupKind_MergeVData,          // sBfClassVData: merge new vtable entries into the original
		HotDataFixupKind_MergeVExt,           // sBfClassVData .vext: merge, then use the new table
		HotDataFixupKind_CopyTypeData,        // sBfTypeData: copy new reflection data over the original
		HotDataFixupKind_LinkStringLiterals   // sStringLiterals: chain the new table onto the original
	};

	struct HotDataFixup
	{
		HotDataFixupKind mKind;
		String mName;
		uint64 mOldAddr;
		uint64 mOldSize;
		uint64 mNewAddr;
		uint64 mNewSize;
	};

	struct HotImage
	{
		uint64 mAddr;
		uint64 mSize;
		int mHotIdx;
		bool mPinned;                    // a data fixup copied or linked its data into the program's own, so it's never freed
		lldb::SBModule mModule;
		String mModulePath;
	};

	struct HotRange
	{
		uint64 mAddr;
		uint64 mSize;
	};

	struct HotVersion
	{
		int mHotIdx;
		Array<lldb::SBModule> mModules;
	};

	struct HotPatchedEntry
	{
		uint64 mNewAddr;
		uint64 mJmpAddr;   // Where the jump to mNewAddr is - the entry, or the end of the prologue
		uint64 mEndAddr;   // End of the bytes we wrote
		bool mNeedsStepTrap;
	};

	struct HotPatch
	{
		String mName;
		uint64 mOldAddr;
		uint64 mOldSize;
		uint64 mNewAddr;
		bool mIncompatibleLambda;   // captures changed - keep the old version, error if it's called
	};

	struct HotWrite
	{
		uint64 mAddr;
		Array<uint8> mOldData;
	};

	struct HotPriorEntry
	{
		uint64 mAddr;
		bool mHadEntry;
		HotPatchedEntry mEntry;
	};

	uint64 mHotHeapStart;
	uint64 mHotHeapSize;
	uint64 mHotHeapUsed;
	uint64 mHotHeapNextHint;
	bool mHotHeapGrowDown;                           // reserving below a shared library, rather than past the executable
	lldb::SBModule mHotBaseModule;                   // the executable or shared library the hot compiled code belongs to
	Dictionary<String, HotSymbol> mHotSymbols;       // global symbols first defined by a hot load → that definition
	Dictionary<String, HotSymbol> mHotPendingSymbols; // definitions from the batch currently being loaded
	Array<HotDataFixup> mHotPendingDataFixups;
	int mHotLoadCount;
	bool mHotLoadApplied;
	Dictionary<uint64, HotPatchedEntry> mHotPatchedEntries; // entry of each hot-replaced method → its jump
	Array<int> mHotInvalidLambdaTrapIds;            // breakpoints on old lambdas with incompatible captures
	Array<int> mHotStepTrapIds;                      // temporary breakpoints for a step-in in progress
	bool mHotExeTlsLoaded;
	lldb::SBModule mHotTlsInfoModule;               // the module the TLS info below was read from
	Dictionary<String, uint64> mHotExeTlsOffsets;    // the executable's thread-local variables → offset in its TLS block
	uint64 mHotTlsBlockSize;                         // the base module's TLS block, rounded to its alignment
	uint64 mHotTlsModuleId;                          // the base module's TLS module id (1 for the executable)
	uint64 mHotTlsExtraOffset;                       // __BFTLS_EXTRA, reserved for new thread-local variables
	uint64 mHotTlsExtraSize;
	uint64 mHotTlsExtraUsed;
	Dictionary<String, uint64> mHotTlsDemangled;        // demangled thread-local names → TLS offset (for evaluation)
	bool mHotTlsDemangledValid;
	Array<HotImage> mHotImages;                      // each hot-loaded object's memory, until freed
	Array<HotRange> mHotFreeRanges;                  // freed hot memory, sorted by address
	Array<HotVersion> mHotVersions;                  // modules added by each hot load, oldest first
	Array<String> mHotModulePaths;                   // copies of hot-loaded objects registered with LLDB
	Dictionary<String, uint64> mHotExternalAddrs;    // cache of symbols resolved through dlsym in the target

protected:
	void DumpSymbolAddrs(const StringImpl& sym);
	void DoCreateBreakpointByName(LLDBBreakpoint* bp);
	void BeginStep(lldb::SBThread& thread, StepKind stepKind);
	bool FunctionHasStatementLines(lldb::SBFunction& function);
	bool IsStepFiltered(lldb::SBFunction& function);
	void IssueStep(lldb::SBThread& thread, StepCall stepCall);
	void ClearStepSpecific();
	bool ContinueStep(lldb::SBThread& thread);
	lldb::SBThread SelectStoppedThread();
	lldb::SBValue FindSplatVariable(lldb::SBFrame& frame, const StringImpl& name);
	lldb::SBValue FindSplatMember(lldb::SBFrame& frame, lldb::SBValue value, const StringImpl& name);
	lldb::SBValue FindFrameThis(lldb::SBFrame& frame);
	lldb::SBValue EvaluateBeefPath(lldb::SBFrame& frame, const StringImpl& expr);
	lldb::SBValue EvaluateInThisContext(lldb::SBFrame& frame, const StringImpl& expr, const StringImpl& thisExpr, String& outText, String& outError);
	lldb::SBValue FindFrameModuleGlobal(lldb::SBFrame& frame, const StringImpl& name);
	bool HasGlobalNamed(const StringImpl& name);
	lldb::SBType HotFindNewestType(const char* typeName);
	lldb::SBValue HotFindStaticVariable(lldb::SBFrame& frame, const StringImpl& qualifier, const StringImpl& name);
	bool HotFindThreadLocalOffset(const char* qualifiedName, uint64& outOffset);
	lldb::SBValue HotFindMemberInNewestTypes(lldb::SBValue value, const StringImpl& name, int depth);
	String RewriteBeefMemberAccess(lldb::SBFrame& frame, const StringImpl& expr);
	String RewriteBeefMemberAccessInSpan(lldb::SBFrame& frame, const StringImpl& expr);
	bool IsClosingBraceLine(lldb::SBLineEntry& lineEntry);
	String BuildBreakpointLogText(const StringImpl& logging);
	lldb::SBType FindBeefType(lldb::SBFrame& frame, const StringImpl& name);
	lldb::SBType FindBeefTypeAnywhere(const StringImpl& typeName);
	lldb::SBValue EvaluateBeefTupleAssign(lldb::SBFrame& frame, const StringImpl& expr, String& outError);
	String BuildAutocomplete(lldb::SBFrame& frame, const StringImpl& expr, int cursorPos);
	String EvaluateMemoryWatch(lldb::SBFrame& frame, const StringImpl& expr, int arrayLength);
	lldb::SBValue EvaluateBeefTypeOp(const StringImpl& expr);
	lldb::SBValue EvaluateBeefCall(lldb::SBFrame& frame, const StringImpl& expr, String& outError);
	lldb::SBValue EvaluateBeefOperand(lldb::SBFrame& frame, const StringImpl& expr, String& outError);
	void SplitBeefArgs(const StringImpl& argsText, Array<String>& outArgs);
	bool FlattenBeefStruct(lldb::SBValue value, Array<String>& outTypes, Array<String>& outTexts);
	bool GetBeefMethodDefaults(const char* mangledName, Array<String>& outDefaults);
	lldb::SBValue CallBeefMethod(lldb::SBFrame& frame, lldb::SBValue thisValue, lldb::SBType staticType, const StringImpl& methodName,
		const Array<lldb::SBValue>& args, bool allowCall, String& outError);
	void CreateOutputPipes();
	void GiveTerminalToTarget(const StringImpl& ttyPath, int pid);
	void RestoreTerminal();
	void CloseOutputPipes();
	void PumpTargetOutput();
	void HotResetState();
	bool HotWaitForStop(String& outError);
	bool HotEvaluate(const StringImpl& expr, uint64& outValue, String& outError);
	bool HotReserveHeap(uint64 minSize, String& outError);
	uint64 HotAlloc(uint64 size, uint64 align, String& outError);
	void HotFree(uint64 addr, uint64 size);
	void HotCleanupImages(int currentHotIdx);
	bool HotFindExeSymbol(const StringImpl& name, HotSymbol& outSymbol);
	bool HotFindCanonicalSymbol(const StringImpl& name, HotSymbol& outSymbol);
	bool HotResolveExternal(const StringImpl& name, uint64& outAddr, String& outError);
	void HotDebugInfoAddrs(LLDBHotObject* obj, Array<addr_target>& outSectionAddrs, Array<uint64>& outSymbolAddrs);
	void HostLoadHotObject(const StringImpl& path, int hotIdx, addr_target imageAddr, int64 imageSize, const Array<addr_target>& sectionAddrs, const Array<uint64>& symbolAddrs);
	void HostFinishHotLoad();
	bool HotResolveObjectSymbol(LLDBHotObject* obj, int symIdx, Array<HotPatch>& patches, uint64& outAddr, String& outError);
	bool HotParseObject(LLDBHotObject* obj, String& outError);
	bool HotPrepareObject(LLDBHotObject* obj, Array<HotPatch>& patches, String& outError);
	void HotChooseBaseModule(const Array<LLDBHotObject*>& objects);
	lldb::SBModule HotGetBaseModule();
	bool HotIsBaseModuleExecutable();
	bool HotGetTlsBlockAddr(lldb::SBFrame& frame, uint64& outAddr);
	bool HotLinkObject(LLDBHotObject* obj, Array<HotPatch>& patches, String& outError);
	bool HotWriteJournaled(uint64 addr, const void* data, uint64 size, Array<HotWrite>& writes);
	bool HotUndoWrites(const Array<HotWrite>& writes);
	bool HotApplyDataFixups(Array<HotWrite>& writes, String& outError);
	void HotRegisterDebugInfo(LLDBHotObject* obj, int hotIdx);
	void HotUnregisterDebugInfo(LLDBHotObject* obj);
	void HotRemoveDebugInfo();
	bool HotIsInPatchedEntry(uint64 addr, uint64* outEntryAddr, HotPatchedEntry* outEntry);
	bool HotGetPatchLayout(const HotPatch& patch, uint64& outJmpAddr, int& outJmpSize, uint64* outPrologueSize);
	void HotSetStepTraps();
	bool HotLoadExeTlsInfo(String& outError);
	bool HotResolveTlsSymbol(LLDBHotObject* obj, int symIdx, uint64& outOffset, String& outError);
	void HotCheckLambdaCaptures(Array<HotPatch>& patches);
	lldb::SBBreakpoint CreateLineBreakpoint(LLDBBreakpoint* bp, int lineNum);
	void HotDeleteVersionBreakpoints(LLDBBreakpoint* bp);
	void HotGetVersionModules(int hotIdx, lldb::SBFileSpecList& outModules);
	int HotFindVersionWithFile(const lldb::SBFileSpec& fileSpec, int belowHotIdx);
	int HotGetModuleVersion(lldb::SBModule module);
	void HotClearStepTraps();
	void FinishStopDebugging();
	void ApplyBreakpointInstrOffset(LLDBBreakpoint* bp, lldb::SBBreakpoint& lldbBreakpoint);
	void FilterNonStatementLocations(lldb::SBBreakpoint& lldbBreakpoint);
	void HotFilterBreakpointLocations(LLDBBreakpoint* bp);
	void SetMemoryWatchpoint(LLDBBreakpoint* bp);
	bool HotStepThreadsPastPatches(const Array<HotPatch>& patches, String& outError);
	bool HotApplyPatches(const Array<HotPatch>& patches, Array<HotWrite>& writes, Array<HotPriorEntry>& outPriorEntries, int& outNumPatched, String& outError);
	bool HotLoadBatch(const Array<String>& objectFiles, int hotIdx, int& outNumPatched, bool& outRestored, String& outError);

	void HostUnsupported(const char* name);
	void HostSyncModules();
	void HostBindLineAddresses(NS_BF_DBG::DbgSrcFile* srcFile, int lineNum, int instrOffset, int hotIdx, Array<addr_target>& outAddrs, int& outLineNum);
	void HostBindBreakpointAddresses(LLDBBreakpoint* bp);
	bool HostHotBindBreakpoint(LLDBBreakpoint* bp, int lineNum, int hotIdx);
	void HostClearAddressBreakpoints(LLDBBreakpoint* bp);
	void HostClearCallStack();
	void HostBuildCallStack();
	void HostReadFrameRegisters(lldb::SBFrame& frame, CPURegisters* registers);
	String HostAddressSourceLocation(intptr address);
	static bool ShadowIsFlipped(const char* query);
	bool HostCoversAddress(intptr address);
	String LLDBAddressSourceLocation(intptr address);
	String LLDBAddressSymbolName(intptr address, bool demangle);
	String LLDBStackFrameInfo(int stackFrameIdx, intptr* addr, String* outFile, int32* outHotIdx, int32* outDefLineStart, int32* outDefLineEnd, int32* outLine, int32* outColumn, int32* outLanguage, int32* outStackSize, int8* outFlags);
	void HostMapFrames();
	int HostToLLDBFrameIdx(int frameIdx);
	bool HostFindThreadLocalAddress(lldb::SBFrame& frame, const char* lldbName, uint64& outAddr);
	void ShadowInit();
	void ShadowCompare(const char* query, const StringImpl& lldbResult, const StringImpl& beefResult);
	void ShadowReportLine(const StringImpl& line);
	void ShadowCheckFrames();
	void ShadowCheckTLS();
	void ShadowCheckLineCalls(addr_target pc);
	void ShadowCheckBreakpoint(LLDBBreakpoint* bp);
	void ShadowCheckEval(const StringImpl& expr, int callStackIdx, int language, DwEvalExpressionFlags expressionFlags, const StringImpl& lldbResult);
	void ShadowCheckAutoExpressions(int callStackIdx, uint64 memoryRangeStart, uint64 memoryRangeLen, const StringImpl& lldbResult);
	String LLDBEvaluate(const StringImpl& expr, int callStackIdx, int cursorPos, int language, DwEvalExpressionFlags expressionFlags);
	String LLDBGetAutoExpressions(int callStackIdx);
	const char* ShadowKnownEvalDifference(const StringImpl& expr, const StringImpl& lldbValue, const StringImpl& beefValue);
	void ShadowWriteReport();

public:
	LLDBDebugger(DebugManager* debugManager);
	~LLDBDebugger();

	lldb::SBType GetBeefDynamicType(lldb::SBValue objectRef);
	lldb::SBType GetBeefDynamicTypeAt(uint64 objAddr);
	bool IsBeefObjectType(lldb::SBType type, int depth = 0);
	lldb::SBValue EvaluateBeefAddrCast(const StringImpl& expr);

	virtual void OutputMessage(const StringImpl& msg) override;
	virtual void OutputRawMessage(const StringImpl& msg) override;
	virtual int GetAddrSize() override;
	virtual bool CanOpen(const StringImpl& fileName, DebuggerResult* outResult) override;
	virtual void OpenFile(const StringImpl& launchPath, const StringImpl& targetPath, const StringImpl& args, const StringImpl& workingDir, const Array<uint8>& envBlock, bool hotSwapEnabled, DbgOpenFileFlags openFileFlags) override;
	virtual bool Attach(int processId, BfDbgAttachFlags attachFlags) override;
	virtual void GetStdHandles(BfpFile** outStdIn, BfpFile** outStdOut, BfpFile** outStdErr) override;
	virtual void Run() override;
	virtual void HotLoad(const Array<String>& objectFiles, int hotIdx) override;
	virtual bool WasHotLoadApplied() override { return mHotLoadApplied; }
	virtual void InitiateHotResolve(DbgHotResolveFlags flags) override;
	virtual intptr GetDbgAllocHeapSize() override;
	virtual String GetDbgAllocInfo() override;
	void DoLaunch();
	static void BFP_CALLTYPE LaunchThreadProc(void* param);
	void WaitForLaunchThread();
	static void BFP_CALLTYPE PendingEvalThreadProc(void* param);
	String DoEvaluate(lldb::SBFrame& frame, const StringImpl& evalExpr, LLDBFormatInfo& fmtInfo, DwEvalExpressionFlags expressionFlags);
	void CleanupPendingEval();
	void InterruptPendingEval(const char* caller);
	bool IsTargetBusy();
	bool IsPausedState();
	void HandleProcessEvent(lldb::StateType state);
	virtual void Update() override;
	virtual void ContinueDebugEvent() override;
	virtual void ForegroundTarget(int altProcessId) override;
	virtual Breakpoint* CreateBreakpoint(const StringImpl& fileName, int lineNum, int wantColumn, int instrOffset) override;
	virtual Breakpoint* CreateMemoryBreakpoint(intptr addr, int byteCount) override;
	virtual Breakpoint* CreateSymbolBreakpoint(const StringImpl& symbolName) override;
	virtual Breakpoint* CreateAddressBreakpoint(intptr address) override;
	virtual void CheckBreakpoint(Breakpoint* breakpoint) override;
	virtual void HotBindBreakpoint(Breakpoint* wdBreakpoint, int lineNum, int hotIdx) override;
	virtual void DeleteBreakpoint(Breakpoint* wdBreakpoint) override;
	virtual void DetachBreakpoint(Breakpoint* wdBreakpoint) override;
	virtual void MoveBreakpoint(Breakpoint* wdBreakpoint, int lineNum, int wantColumn, bool rebindNow) override;
	virtual void MoveMemoryBreakpoint(Breakpoint* wdBreakpoint, intptr addr, int byteCount) override;
	virtual void DisableBreakpoint(Breakpoint* wdBreakpoint) override;
	virtual void SetBreakpointCondition(Breakpoint* wdBreakpoint, const StringImpl& condition) override;
	virtual void SetBreakpointLogging(Breakpoint* wdBreakpoint, const StringImpl& logging, bool breakAfterLogging) override;
	virtual Breakpoint* FindBreakpointAt(intptr address) override;
	virtual Breakpoint* GetActiveBreakpoint() override;
	virtual void BreakAll() override;
	virtual bool TryRunContinue() override;
	virtual void StepInto(bool inAssembly) override;
	virtual void StepIntoSpecific(intptr addr) override;
	virtual void StepOver(bool inAssembly) override;
	virtual void StepOut(bool inAssembly) override;
	virtual void SetNextStatement(bool inAssembly, const StringImpl& fileName, int64 lineNumOrAsmAddr, int wantColumn) override;
	virtual String Evaluate(const StringImpl& expr, int callStackIdx, int cursorPos, int language, DwEvalExpressionFlags expressionFlags) override;
	virtual String EvaluateContinue() override;
	virtual void EvaluateContinueKeep() override;
	virtual String EvaluateToAddress(const StringImpl& expr, int callStackIdx, int cursorPos) override;
	virtual String EvaluateAtAddress(const StringImpl& expr, intptr atAddr, int cursorPos) override;
	virtual String GetCollectionContinuation(const StringImpl& continuationData, int callStackIdx, int count) override;
	virtual String GetAutoExpressions(int callStackIdx, uint64 memoryRangeStart, uint64 memoryRangeLen) override;
	virtual String GetAutoLocals(int callStackIdx, bool showRegs) override;
	virtual String CompactChildExpression(const StringImpl& expr, const StringImpl& parentExpr, int callStackIdx) override;
	virtual String GetProcessInfo() override;
	virtual int GetProcessId() override;
	virtual String GetThreadInfo() override;
	virtual void SetActiveThread(int threadId) override;
	virtual int GetActiveThread() override;
	virtual void FreezeThread(int threadId) override;
	virtual void ThawThread(int threadId) override;
	virtual bool IsActiveThreadWaiting() override;
	virtual void ClearCallStack() override;
	virtual void UpdateCallStack(bool slowEarlyOut = true) override;
	virtual int GetCallStackCount() override;
	virtual int GetRequestedStackFrameIdx() override;
	virtual int GetBreakStackFrameIdx() override;
	virtual bool ReadMemory(intptr address, uint64 length, void* dest, bool local = false) override;
	virtual bool WriteMemory(intptr address, void* src, uint64 length) override;
	virtual DbgMemoryFlags GetMemoryFlags(intptr address) override;
	virtual void UpdateRegisterUsage(int stackFrameIdx) override;
	virtual void GetCodeAddrInfo(intptr addr, intptr inlineCallAddr, String* outFile, int* outHotIdx, int* outDefLineStart, int* outDefLineEnd, int* outLine, int* outColumn) override;
	virtual void GetStackAllocInfo(intptr addr, int* outThreadId, int* outStackIdx) override;
	virtual String GetStackFrameInfo(int stackFrameIdx, intptr* addr, String* outFile, int32* outHotIdx, int32* outDefLineStart, int32* outDefLineEnd, int32* outLine, int32* outColumn, int32* outLanguage, int32* outStackSize, int8* outFlags) override;
	virtual String Callstack_GetStackFrameOldFileInfo(int stackFrameIdx) override;
	virtual int GetJmpState(int stackFrameIdx) override;
	virtual intptr GetStackFrameCalleeAddr(int stackFrameIdx) override;
	virtual String GetStackMethodOwner(int stackFrameIdx, int& language) override;
	virtual String FindCodeAddresses(const StringImpl& fileName, int line, int column, bool allowAutoResolve) override;
	virtual String GetAddressSourceLocation(intptr address) override;
	virtual String GetAddressSymbolName(intptr address, bool demangle) override;
	virtual String DisassembleAtRaw(intptr address) override;
	virtual String DisassembleAt(intptr address) override;
	virtual String FindLineCallAddresses(intptr address) override;
	virtual String GetCurrentException() override;
	virtual String GetModulesInfo() override;
	virtual void SetAliasPath(const StringImpl& origPath, const StringImpl& localPath) override;
	virtual void CancelSymSrv() override;
	virtual bool HasPendingDebugLoads() override;
	virtual int LoadImageForModule(const StringImpl& moduleName, const StringImpl& debugFileName) override;
	virtual int LoadDebugInfoForModule(const StringImpl& moduleName) override;
	virtual int LoadDebugInfoForModule(const StringImpl& moduleName, const StringImpl& debugFileName) override;
	virtual void StopDebugging() override;
	virtual void Terminate() override;
	virtual void Detach() override;
	virtual Profiler* StartProfiling() override;
	virtual Profiler* PopProfiler() override;
	virtual void ReportMemory(MemReporter* memReporter) override;
	virtual bool IsOnDemandDebugger() override;
	virtual bool GetEmitSource(const StringImpl& filePath, String& outText) override;

	virtual void Fail(const StringImpl& error) override;
	virtual addr_target GetTLSOffset(int tlsIndex) override;
	virtual int EnableWriting(intptr address, int size) override;
	virtual int SetProtection(intptr address, int size, int prot) override;
	virtual bool IsMiniDumpDebugger() override;
	virtual int GetActiveThreadId() override;
	virtual int GetEvalThreadId() override;
	virtual bool IsMemoryBreakpointSizeValid(addr_target addr, int size) override;
	virtual bool HasMemoryBreakpoint(addr_target addr, int size) override;
	virtual String GetActiveThreadName() override;
	virtual void ClearExplicitStopThread() override;
	virtual int GetActiveBreakpointHitCount() override;
	virtual String GetActiveBreakpointCondition() override;
	virtual int GetTargetProcessId() override;
	virtual bool PopulateRegisters(CPURegisters* registers) override;
	virtual bool AssignToReg(int callStackIdx, NS_BF_DBG::DbgTypedValue reg, NS_BF_DBG::DbgTypedValue value, String& outError) override;
	virtual bool SetRegisters(CPURegisters* registers) override;
	virtual void SaveAllRegisters() override;
	virtual void RestoreAllRegisters() override;
	virtual void PushValue(CPURegisters* registers, int64 val) override;
	virtual void PushValue(CPURegisters* registers, const NS_BF_DBG::DbgTypedValue& typedValue) override;
	virtual void SetThisRegister(CPURegisters* registers, addr_target val) override;
	virtual void AddParamValue(int paramIdx, bool hadThis, CPURegisters* registers, const NS_BF_DBG::DbgTypedValue& typedValue) override;
	virtual bool CheckNeedsSRetArgument(NS_BF_DBG::DbgType* retType) override;
	virtual NS_BF_DBG::DbgTypedValue ReadReturnValue(CPURegisters* registers, NS_BF_DBG::DbgType* type) override;
	virtual bool WantsHotHeap() override;
	virtual addr_target ReserveHotHeapMemory(addr_target address, int size) override;
	virtual void ReleaseHotHeapMemory(addr_target address) override;
	virtual void ReserveHotTargetMemory(int size) override;
	virtual addr_target AllocHotTargetMemory(int size, bool canExecute, bool canWrite, int* outAllocSize) override;
	virtual void ReleaseHotTargetMemory(addr_target addr, int size) override;
	virtual bool WriteInstructions(intptr address, void* src, uint64 length) override;
	virtual bool SetHotJump(NS_BF_DBG::DbgSubprogram* oldSubprogram, addr_target newTarget, int newTargetSize) override;
	virtual void PhysSetBreakpoint(addr_target address) override;
	virtual addr_target DecodeThunk(addr_target address, DbgModuleMemoryCache* memoryCache) override;
	virtual bool DecodeInstruction(addr_target address, DbgModuleMemoryCache* memoryCache, CPUInst* inst) override;
	virtual bool DecodeInstInfo(addr_target address, DbgModuleMemoryCache* memoryCache, CPURegisters* registers, NS_BF_DBG::DbgInstInfo* outInfo) override;
	virtual bool GetTLSBlockAddr(NS_BF_DBG::DbgModule* dbgModule, CPURegisters* registers, addr_target& outAddr) override;
	virtual DbgBreakKind GetDbgBreakKind(addr_target address, DbgModuleMemoryCache* memoryCache, intptr_target* regs, intptr_target* outObjectPtr) override;
	using NS_BF_DBG::DbgTargetHost::ReadMemory;
};

NS_BF_END

#endif
