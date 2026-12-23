#pragma once

#include "../../BeefySysLib/Common.h"
#include "../util/CritSect.h"

NS_BF_BEGIN

class CrashCatcher
{
public:
	struct CrashInfoEntry
	{
		BfpCrashInfoFunc mFunc;
		void* mUserData;
	};

public:
	Array<CrashInfoEntry> mCrashInfoFuncs;
	String mCrashInfo;
	bool mCrashed;
	bool mInitialized;
	CritSect mBfpCritSect;	
	EXCEPTION_POINTERS* mExceptionPointers;
	LPTOP_LEVEL_EXCEPTION_FILTER mPreviousFilter;
	bool mDebugError;
	bool mCloseRequested;
	BfpCrashReportKind mCrashReportKind;	
	String mRelaunchCmd;

public:
	CrashCatcher();

	virtual void Init();
	virtual void AddCrashInfoFunc(BfpCrashInfoFunc crashInfoFunc, void* userData);
	virtual void RemoveCrashInfoFunc(BfpCrashInfoFunc crashInfoFunc, void* userData);
	virtual void AddInfo(const StringImpl& str);

	virtual void Test();
	virtual void Crash(const StringImpl& str);
	virtual void SetCrashReportKind(BfpCrashReportKind crashReportKind);
	virtual void SetRelaunchCmd(const StringImpl& relaunchCmd);

	void RunCrashInfoFuncs();

	static CrashCatcher* Get();
	static BfpCrashReportKind GetCrashReportKind();
	static int Shutdown();
};

NS_BF_END
