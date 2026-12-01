using System;
using System.Collections;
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

		static bool sTargetDone;
		static int32 sWaitersDone;

		[Test]
		static void TestConcurrentJoins()
		{
			// Several threads wait on one thread at once, polling it, waiting with a timeout and waiting with
			//  none. On POSIX only one of them may join it, and every one must see it finish, and only then
			sTargetDone = false;
			sWaitersDone = 0;

			WaitEvent release = scope .();
			Thread target = scope .(new () =>
				{
					release.WaitFor();
					sTargetDone = true;
				});
			target.Start(false);

			List<Thread> waiters = scope .();
			for (int i < 6)
			{
				int kind = i % 3;
				Thread waiter = new .(new () =>
					{
						bool finished = false;
						if (kind == 0)
						{
							// Bounded, so a broken join fails the test rather than hanging it
							for (int pollIdx < 10000)
							{
								if (target.Join(0))
								{
									finished = true;
									break;
								}
								Thread.Sleep(1);
							}
						}
						else if (kind == 1)
							finished = target.Join(10000);
						else
							finished = target.Join(-1);
						if ((finished) && (sTargetDone))
							Interlocked.Increment(ref sWaitersDone);
					});
				waiter.Start(false);
				waiters.Add(waiter);
			}

			// Let the waiters get into their waits before the thread finishes
			Thread.Sleep(20);
			release.Set();

			for (var waiter in waiters)
			{
				waiter.Join();
				delete waiter;
			}
			Test.Assert(sWaitersDone == 6);
			Test.Assert(!target.IsAlive);
			Test.Assert(target.Join(0));
		}
	}
}
