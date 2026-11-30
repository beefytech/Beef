#pragma warning disable 168

using System;

namespace Tests
{
	class Tuples
	{
		class ClassA
		{
			public static int operator<=>(Self lhs, Self rhs)
			{
				return 0;
			}
		}

		public static void Add(ref (int32, float) val)
		{
			val.0 += 100;
			val.1 += 200;
		}

		[Test]
		public static void TestBasic()
		{
			let (a, b, c) = (1, 2, 3);
			Test.Assert(a == 1);
			Test.Assert(b == 2);
			Test.Assert(c == 3);
			Test.Assert(typeof(decltype(a)) == typeof(int));

			(int32, float) tVal1 = (1, 2.0f);
			// Allow conversion from named to unnamed
			tVal1 = (int32 a, float b)(2, 3.0f);

			let v0 = tVal1.0;
			Test.Assert(v0 == 2);

			Add(ref tVal1);
			Test.Assert(tVal1 == (a: 102, b: 203));

			ClassA ca0 = scope .();
			ClassA ca1 = scope .();
			Test.Assert((ca0, ca0) == (ca1, ca1));
		}

		class ValClass
		{
			public int mA;

			public int Prop
			{
				set
				{
					mA = value;
				}
			}
		}

		[Test]
		public static void TestDecompose()
		{
			ValClass vc = scope .();

			uint8 zz = 202;
			(var val0, vc.Prop) = (101, zz);
			Test.Assert(val0 == 101);
			Test.Assert(vc.mA == 202);

			let tup0 = (111, 222);
			(int a, int b) tup1 = tup0;
			Test.Assert(tup0.0 == 111);
			Test.Assert(tup0.1 == 222);
		}

		[Test]
		public static void TestOperatorElements()
		{
			int64 a = 1024;
			int64 b = 3;
			bool c = true;
			int64[3] arr = .(1, 2, 3);

			let t = (a, a >> 3, a > 3, a < 3, a * b, c ? a : b, arr[1] >> 1, a >> b);
			Test.Assert(t.1 == 128);
			Test.Assert(t.2);
			Test.Assert(!t.3);
			Test.Assert(t.4 == 3072);
			Test.Assert(t.5 == 1024);
			Test.Assert(t.6 == 1);
			Test.Assert(t.7 == 128);

			(int64 x, int64? y) = (a, 3);
			Test.Assert(x == 1024);
			Test.Assert(y == 3);

			int64 v = 7;
			(int64 w, int64* z) = (a, &v);
			Test.Assert(w == 1024);
			Test.Assert(*z == 7);

			let pair = (a, (int64?)3);
			if (pair case (int64 p, int64? q))
				Test.Assert((p == 1024) && (q == 3));
			else
				Test.Assert(false);
		}
	}
}
  