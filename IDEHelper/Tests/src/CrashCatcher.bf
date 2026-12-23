#pragma warning disable 168

using System;
using System.Diagnostics;
using System.IO;
using System.Threading;

namespace Tests
{
	class CrashCatcher
	{
#if BF_PLATFORM_LINUX
		// glibc's struct sigaction on x86_64 and aarch64: the handler, a 1024-bit signal set,
		// the flags, and the restorer.
		[CRepr]
		struct SigAction
		{
			public void* mHandler;
			public uint64[16] mMask;
			public int32 mFlags;
			public void* mRestorer;
		}

		[CLink]
		static extern int32 sigaction(int32 sig, SigAction* action, SigAction* oldAction);

		const int32 SIGTRAP = 5;
		const int32 SIGSEGV = 11;

		// The runtime installs its crash catcher at startup on Linux as on Windows, so a crash
		// reports its signal and a backtrace instead of ending with "Segmentation fault" alone.
		// The test runner installs no SIGSEGV handler of its own, so a handler here is the
		// runtime's.
		[Test]
		public static void TestInstalledOnLinux()
		{
			SigAction current = default;
			Test.Assert(sigaction(SIGSEGV, null, &current) == 0);
			Test.Assert(current.mHandler != null); // SIG_DFL is null

			// Debug.Break() with no debugger attached reports too
			current = default;
			Test.Assert(sigaction(SIGTRAP, null, &current) == 0);
			Test.Assert(current.mHandler != null);
		}

		// glibc's stack_t on x86_64 and aarch64
		[CRepr]
		struct SignalStack
		{
			public void* mSp;
			public int32 mFlags;
			public int mSize;
		}

		[CLink]
		static extern int32 sigaltstack(SignalStack* stack, SignalStack* oldStack);

		const int32 SS_DISABLE = 2;

		static bool HasSignalStack()
		{
			SignalStack current = default;
			return (sigaltstack(null, &current) == 0) && ((current.mFlags & SS_DISABLE) == 0);
		}

		// sigaltstack is per-thread and a new thread starts without one, so the runtime gives each
		// thread it creates its own. Without it, a stack overflow on that thread can't be reported.
		[Test]
		public static void TestThreadSignalStack()
		{
			Test.Assert(HasSignalStack());

			bool threadHasSignalStack = false;
			Thread thread = scope .(new [&] () =>
				{
					threadHasSignalStack = HasSignalStack();
				});
			thread.Start(false);
			thread.Join();
			Test.Assert(threadHasSignalStack);
		}
#endif

		// Not on Win32, where walking the stack crashes the crash catcher itself and nothing is reported
#if BF_PLATFORM_LINUX || (BF_PLATFORM_WINDOWS && BF_64_BIT)
		// These tests crash for real: they start this executable again with cCrashTestVar set, which makes the static
		// constructor below crash it before it gets to the test runner, and then check the report it leaves on stderr.
		const String cCrashTestVar = "BF_CRASH_TEST";

		// What a thread is doing, as a program would keep it for its crash info function
		[ThreadStatic]
		static char8* sThreadNote;

		static void WriteStr(Platform.BfpCrashWriteFunc write, char8* str)
		{
			write(str, (int32)String.StrLen(str));
		}

		static void WriteThreadNote(Platform.BfpCrashWriteFunc write, void* userData)
		{
			if (sThreadNote == null)
				return;
			WriteStr(write, (char8*)userData);
			WriteStr(write, sThreadNote);
		}

		static void WriteUserData(Platform.BfpCrashWriteFunc write, void* userData)
		{
			WriteStr(write, (char8*)userData);
		}

		static void CrashWhileWriting(Platform.BfpCrashWriteFunc write, void* userData)
		{
			WriteStr(write, "Before the second crash");
			Crash();
		}

		static int sBadAddress = 8;

		static void Crash()
		{
			*(int32*)(void*)sBadAddress = 1;
		}

		static this()
		{
			String mode = scope .();
			if (Environment.GetEnvironmentVariable(cCrashTestVar, mode) case .Err)
				return;

			Runtime.SetCrashReportKind(.PrintOnly); // No dialog
			sThreadNote = "Orb.onUpdate";
			Runtime.AddCrashInfoFunc(=> WriteThreadNote, (char8*)"In: ");

			switch (mode)
			{
			case "Thread":
				Thread thread = scope .(new () =>
					{
						sThreadNote = "Gate.onOpen";
						Crash();
					});
				thread.Start(false);
				thread.Join();
			case "Remove":
				// A removed function's place is reused by the next one added
				Runtime.AddCrashInfoFunc(=> WriteUserData, (char8*)"First");
				Runtime.AddCrashInfoFunc(=> WriteUserData, (char8*)"Second");
				Runtime.RemoveCrashInfoFunc(=> WriteUserData, (char8*)"First");
				Runtime.RemoveCrashInfoFunc(=> WriteThreadNote, (char8*)"In: ");
				Runtime.AddCrashInfoFunc(=> WriteUserData, (char8*)"Third");
				Crash();
			case "FatalError":
				Runtime.FatalError("Test fatal error");
			case "RuntimeError":
				Runtime.[Friend]SetErrorString("Test runtime error");
				Crash();
			case "CrashInCallback":
				Runtime.AddCrashInfoFunc(=> CrashWhileWriting);
				Crash();
			}
			Internal.FatalError("Expected a crash");
		}

		static void GetCrashReport(StringView mode, String outReport)
		{
			String exePath = scope .();
			Environment.GetExecutableFilePath(exePath);

			ProcessStartInfo info = scope .();
			info.UseShellExecute = false;
			info.CreateNoWindow = true;
			info.RedirectStandardError = true;
			info.SetFileName(exePath);
			info.AddEnvironmentVariable(cCrashTestVar, mode);

			SpawnedProcess process = scope .();
			Test.Assert(process.Start(info) case .Ok);
			FileStream stdErr = scope .();
			Test.Assert(process.AttachStandardError(stdErr) case .Ok);
			StreamReader reader = scope .(stdErr);
			reader.ReadToEnd(outReport).IgnoreError();
			outReport.Replace("\r", "");

			Test.Assert(process.ExitCode != 0);
			Test.Assert(outReport.Contains("**** FATAL APPLICATION ERROR ****"), outReport);
		}

		static void AssertReported(String report, String expected)
		{
			Test.Assert(report.Contains(expected), scope $"Expected '{expected}' in: {report}");
		}

		// The parts of a report that don't come from the crash info functions
		static void AssertHasCrash(String report)
		{
#if BF_PLATFORM_WINDOWS
			AssertReported(report, "Exception: Access Violation");
#else
			AssertReported(report, "Signal: SIGSEGV");
			AssertReported(report, "Backtrace");
#endif
		}

		[Test]
		public static void TestCrashInfoFunc_RunsOnCrashingThread()
		{
			String report = scope .();
			GetCrashReport("Thread", report);
			AssertHasCrash(report);
			AssertReported(report, "\nIn: Gate.onOpen\n");
			Test.Assert(!report.Contains("Orb.onUpdate"), report);
		}

		[Test]
		public static void TestCrashInfoFunc_Remove()
		{
			String report = scope .();
			GetCrashReport("Remove", report);
			AssertHasCrash(report);
			AssertReported(report, "\nSecond\n");
			AssertReported(report, "\nThird\n");
			Test.Assert(!report.Contains("First"), report);
			Test.Assert(!report.Contains("In: "), report);
		}

		[Test]
		public static void TestCrashInfoFunc_FatalError()
		{
			String report = scope .();
			GetCrashReport("FatalError", report);
			AssertReported(report, "Test fatal error");
			AssertReported(report, "\nIn: Orb.onUpdate\n");
		}

		// The runtime reports its own errors through the same functions
		[Test]
		public static void TestCrashInfoFunc_RuntimeError()
		{
			String report = scope .();
			GetCrashReport("RuntimeError", report);
			AssertHasCrash(report);
			AssertReported(report, "\nBeef Error: Test runtime error\n");
		}

		// A crash info function that crashes doesn't cost us the rest of the report
		[Test]
		public static void TestCrashInfoFunc_CrashInCallback()
		{
			String report = scope .();
			GetCrashReport("CrashInCallback", report);
			AssertHasCrash(report);
			AssertReported(report, "\nIn: Orb.onUpdate\n");
			AssertReported(report, "\nBefore the second crash");
		}
#endif
	}
}
