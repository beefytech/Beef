using System;
using System.Threading;

namespace Tests
{
	class Threads
	{
		[Test]
		static void TestJoinAfterJoined()
		{
			Thread thread = scope Thread(new () => { });
			thread.Start(false);
			Test.Assert(thread.Join(-1));

			// A thread that has been joined stays joined. Polling it again, as a caller waiting on
			//  several threads does, must not report it as still running
			Test.Assert(thread.Join(0));
			Test.Assert(thread.Join(0));
			Test.Assert(thread.Join(10));
		}
	}
}
