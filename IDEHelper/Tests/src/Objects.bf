using System;

namespace Tests
{
	class Objects
	{
		class ClassA
		{
			public int mA = 1;

			this
			{
				mA *= 11;
			}

			public this()
			{
				mA += 100;
			}

			public virtual void MethodA()
			{

			}
		}

		class ClassB : ClassA
		{
			public override void MethodA()
 			{
				 base.MethodA();
			}
		}

		[Test]
		public static void TestBasics()
		{
			ClassA ca = scope .();
			Test.Assert(ca.mA == 111);
		}

		static int sDtorLog;

		static void LogDtor(int step)
		{
			sDtorLog = sDtorLog * 10 + step;
		}

		class DtorBase
		{
			public int mBaseField = 0 ~ LogDtor(5);
			public bool mEarly;

			public ~this()
			{
				LogDtor(4);
				if (mEarly)
					return;
				LogDtor(9);
			}
		}

		class DtorDerived : DtorBase
		{
			public int mField = 0 ~ LogDtor(3);

			public ~this()
			{
				defer:: LogDtor(2);
				scope:: DtorScoped();
				LogDtor(1);
				if (mEarly)
					return;
				LogDtor(8);
			}
		}

		class DtorScoped
		{
			public ~this()
			{
				LogDtor(6);
			}
		}

		class DtorLastReturn
		{
			public int mField = 0 ~ LogDtor(7);

			public ~this()
			{
				LogDtor(1);
				return;
			}
		}

		class DtorAfterReturn
		{
			public bool mEarly;
			public int mA = 0 ~ { LogDtor(3); if (mEarly) return; LogDtor(4); };
			public int mB = 0 ~ LogDtor(5);

			public ~this()
			{
				LogDtor(1);
				if (mEarly)
					return;
				defer:: LogDtor(2);
				scope:: DtorScoped();
				LogDtor(8);
			}
		}

		[Test]
		public static void TestDtorReturn()
		{
			sDtorLog = 0;
			delete new DtorDerived();
			Test.Assert(sDtorLog == 18349562);

			sDtorLog = 0;
			delete new DtorDerived() { mEarly = true };
			Test.Assert(sDtorLog == 134562);

			sDtorLog = 0;
			delete new DtorLastReturn();
			Test.Assert(sDtorLog == 17);

			sDtorLog = 0;
			delete new DtorAfterReturn();
			Test.Assert(sDtorLog == 1853462);

			sDtorLog = 0;
			delete new DtorAfterReturn() { mEarly = true };
			Test.Assert(sDtorLog == 153);
		}
	}
}
