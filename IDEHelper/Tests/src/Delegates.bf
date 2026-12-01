#pragma warning disable 168

using System;

namespace System
{
	extension Event<T>
	{
		public implicit void operator+=(T dlg) mut
		{
			Add(dlg);
		}
	}
}

namespace Tests
{
	class Delegates
	{
		struct Valueless
		{
			public int MutMethod(int a) mut
			{
				return 210 + a;
			}

			public int NonMutMethod(int a)
			{
				return 210 + a;
			}
		}

		struct Splattable
		{
			public int32 mA = 10;
			public int16 mB = 200;

			public int MutMethod(int a) mut
			{
				mB += 100;
				return mA + mB + a;
			}

			public int NonMutMethod(int a)
			{
				return mA + mB + a;
			}

			public void TestLambda() mut
			{
				delegate int(ref int a, ref int b) dlg = scope [&] (a, b) => 
				{
					a += 20;
					b += 30;
					mA++;
					return mA + a + b;
				};

				mA = 100;
				int testA = 8;
				int testB = 9;
				Test.Assert(dlg(ref testA, ref testB) == 100+1 + 20+8 + 30+9);
				Test.Assert(testA == 28);
				Test.Assert(testB == 39);
				Test.Assert(mA == 101);
			}
		}

		struct NonSplattable
		{
			public int32 mA = 10;
			public int16 mB = 200;
			public int64 mC = 300;
			public int64 mD = 400;

			public int MutMethod(int a) mut
			{
				mB += 100;
				return mA + mB + a;
			}

			public int NonMutMethod(int a)
			{
				return mA + mB + a;
			}
		}

		class ClassA
		{
			public int mA;

			public void TestLambda()
			{
				delegate int(ref int a, ref int b) dlg = scope (a, b) => 
				{
					a += 20;
					b += 30;
					mA++;
					return mA + a + b;
				};

				mA = 100;
				int testA = 8;
				int testB = 9;
				Test.Assert(dlg(ref testA, ref testB) == 100+1 + 20+8 + 30+9);
				Test.Assert(testA == 28);
				Test.Assert(testB == 39);
				Test.Assert(mA == 101);
			}
		}

		class ClassB<T>
		{
			public delegate int DelegateB(T val);
		}

		[CRepr]
		struct Vector3f
		{
			public float mX;
			public float mY;
		}

		static Vector3f GetVector3f()
		{
			return .() { mX = 101, mY = 102 };
		}

		[Test]
		public static void TestBasics()
		{
			delegate int(int a) dlg;

			Valueless val0 = .();
			dlg = scope => val0.MutMethod;
			Test.Assert(dlg(9) == 219);
			dlg = scope => val0.NonMutMethod;
			Test.Assert(dlg(9) == 219);

			Splattable val1 = .();
			dlg = scope => val1.MutMethod;
			Test.Assert(dlg(9) == 319);
			dlg = scope => val1.NonMutMethod;
			Test.Assert(dlg(9) == 219);
			Test.Assert(val1.mB == 200);

			dlg = scope => (ref val1).MutMethod;
			Test.Assert(dlg(9) == 319);
			dlg = scope => (ref val1).NonMutMethod;
			Test.Assert(dlg(9) == 319);
			Test.Assert(val1.mB == 300);

			NonSplattable val2 = .();
			dlg = scope => val2.MutMethod;
			Test.Assert(dlg(9) == 319);
			dlg = scope => val2.NonMutMethod;
			Test.Assert(dlg(9) == 219);
			Test.Assert(val2.mB == 200);

			dlg = scope => (ref val2).MutMethod;
			Test.Assert(dlg(9) == 319);
			dlg = scope => (ref val2).NonMutMethod;
			Test.Assert(dlg(9) == 319);
			Test.Assert(val2.mB == 300);

			val1.TestLambda();
			ClassA ca = scope .();
			ca.TestLambda();

			ClassB<int8>.DelegateB dlg2 = scope (val) => val + 123;
			Test.Assert(dlg2(3) == 126);

			void LocalEventHandler(Object sender, EventArgs e)
			{

			}

			Event<EventHandler> e = .();
			e += new (sender, e) => {};
			e += new => LocalEventHandler;
			e.Dispose();

			delegate Vector3f() vecDlg = scope => GetVector3f;
			Test.Assert(vecDlg().mX == 101);

			int allocCount = 0;

			Action act = null;
			for (int i = 0; i < 10; i++)
			{
				int j = i / 3;
			    Action newAct = scope:: () =>
			    {
			        Console.WriteLine($"act {j}");
			    };

			    if (act == null || act != newAct)
			    {
			        act = newAct;
			        allocCount++;
			    }
				else
				{
					Test.Assert(act.GetHashCode() == newAct.GetHashCode());
				}
			}
			Test.Assert(allocCount == 4);
		}

		public static void Modify(ref int a, ref Splattable b)
		{
			a += 1000;
			b.mA += 2000;
			b.mB += 3000;
		}

		[Test]
		public static void TestRefs()
		{
			delegate void(ref int a, ref Splattable b) dlg = scope => Modify;

			int a = 123;
			Splattable splat = .();
			splat.mA = 234;
			splat.mB = 345;

			dlg(ref a, ref splat);
			Test.Assert(a == 1123);
			Test.Assert(splat.mA == 2234);
			Test.Assert(splat.mB == 3345);
		}

		struct SretPos
		{
			public uint32 mLine;
			public uint32 mColumn;
		}

		struct SretSel
		{
			public SretPos mAnchor;
			public SretPos mHead;
		}

		static SretPos MoveSel(delegate SretPos(SretSel s, ref float goal) move, ref float goal)
		{
			SretSel s = .();
			s.mHead.mLine = 7;
			s.mHead.mColumn = 9;
			return move(s, ref goal);
		}

		// The invoke thunk passes the sret arg itself, so the call's parameter attributes must skip it: else the
		//  ref's dereferenceable lands on the lowered struct's second half and LLVM rejects the module
		[Test]
		public static void TestSretBeforeLoweredAndRef()
		{
			float goal = 1;
			SretPos pos = MoveSel(scope (s, goal) => { goal += 1; return s.mHead; }, ref goal);
			Test.Assert(pos.mLine == 7);
			Test.Assert(pos.mColumn == 9);
			Test.Assert(goal == 2);

			uint32 add = 3;
			pos = MoveSel(scope [&] (s, goal) => { goal += add; return .() { mLine = s.mHead.mLine + add, mColumn = s.mHead.mColumn }; }, ref goal);
			Test.Assert(pos.mLine == 10);
			Test.Assert(pos.mColumn == 9);
			Test.Assert(goal == 5);
		}

		public static void TestCasting()
		{
			delegate int(int, int) dlg0 = scope (a, b) => 1;
			delegate int(int a, int b) dlg1 = dlg0;
			delegate int(int a2, int b2) dlg2 = (.)dlg1;
			delegate int(float a, float b) dlg3 = scope (a, b) => 2;

			Object obj = dlg0;
			dlg1 = (.)obj;
			dlg2 = (.)obj;
			Test.Assert(obj is delegate int(int a, int b));
			Test.Assert(!(obj is delegate int(float a, float b)));

			function int(int, int) func0 = null;
			function int(int a, int b) func1 = func0;
			function int(int a2, int b2) func2 = (.)func1;
		}

		struct Pair
		{
			public int32 mA, mB;

			public this(int32 a, int32 b)
			{
				mA = a;
				mB = b;
			}

			public int Sum(int add) => mA + mB + add;

			[CallingConvention(.Cdecl)]
			public int SumCdecl(int add) => mA + mB + add;

			public Pair Swapped() => .(mB, mA);

			[CallingConvention(.Cdecl)]
			public Pair SwappedCdecl() => .(mB, mA);
		}

		enum Shade : int32
		{
			case Light, Mid, Dark;

			public int Code(int add) => (int)this * 10 + add;

			[CallingConvention(.Cdecl)]
			public int CodeCdecl(int add) => (int)this * 10 + add;
		}

		struct Triple
		{
			public int mA, mB, mC;

			public this(int a, int b, int c)
			{
				mA = a;
				mB = b;
				mC = c;
			}
		}

		class PairBias
		{
			public int32 mBias = 100;

			public int SumPair(Pair p) => mBias + p.mA + p.mB;
		}

		static Pair SwapPair(Pair p) => .(p.mB, p.mA);

		[CallingConvention(.Cdecl)]
		static Pair SwapPairCdecl(Pair p) => .(p.mB, p.mA);

		static int SumTriple(Triple t) => t.mA + t.mB + t.mC;

		static int SumMixed(int a, Pair p, Triple t) => a * 1000 + (p.mA + p.mB) * 100 + t.mA + t.mB + t.mC;

		static function [CallingConvention(.Cdecl)] Pair(Pair p) sSwapPairFunc = => SwapPair;

		// A calling convention stops a method splatting its struct params, so a delegate's Invoke and the method bound to
		//  it can pass a struct differently, and the delegate has to repack it
		[Test]
		public static void TestCallingConventionStructs()
		{
			delegate [CallingConvention(.Cdecl)] Pair(Pair p) dlgCdecl = scope => SwapPair;
			Pair pair = dlgCdecl(.(3, 4));
			Test.Assert((pair.mA == 4) && (pair.mB == 3));

			delegate [CallingConvention(.Cdecl)] Pair(Pair p) dlgBothCdecl = scope => SwapPairCdecl;
			pair = dlgBothCdecl(.(5, 6));
			Test.Assert((pair.mA == 6) && (pair.mB == 5));

			delegate Pair(Pair p) dlgDefault = scope => SwapPairCdecl;
			pair = dlgDefault(.(7, 8));
			Test.Assert((pair.mA == 8) && (pair.mB == 7));

			delegate [CallingConvention(.Cdecl)] int(Triple t) dlgTriple = scope => SumTriple;
			Test.Assert(dlgTriple(.(1, 2, 3)) == 6);

			PairBias pairBias = scope .();
			delegate [CallingConvention(.Cdecl)] int(Pair p) dlgMember = scope => pairBias.SumPair;
			Test.Assert(dlgMember(.(3, 4)) == 107);

			int32 bias = 10;
			Triple Make(Pair p, Triple t) => .(p.mA + bias, p.mB + t.mB, t.mC);
			delegate [CallingConvention(.Cdecl)] Triple(Pair p, Triple t) dlgLocal = scope => Make;
			Triple triple = dlgLocal(.(1, 2), .(3, 4, 5));
			Test.Assert((triple.mA == 11) && (triple.mB == 6) && (triple.mC == 5));
		}

		// The same goes for a function, which points at a thunk that repacks the args when the method takes them differently
		[Test]
		public static void TestCallingConventionFunctionStructs()
		{
			function [CallingConvention(.Cdecl)] Pair(Pair p) funcCdecl = => SwapPair;
			Pair pair = funcCdecl(.(3, 4));
			Test.Assert((pair.mA == 4) && (pair.mB == 3));

			pair = sSwapPairFunc(.(9, 10));
			Test.Assert((pair.mA == 10) && (pair.mB == 9));

			function Pair(Pair p) funcDefault = => SwapPairCdecl;
			pair = funcDefault(.(5, 6));
			Test.Assert((pair.mA == 6) && (pair.mB == 5));

			function [CallingConvention(.Cdecl)] int(int a, Pair p, Triple t) funcMixed = => SumMixed;
			Test.Assert(funcMixed(5, .(1, 2), .(3, 4, 5)) == 5312);

			Pair thisPair = .(3, 4);
			function [CallingConvention(.Cdecl)] int(Pair this, int add) funcThis = => Pair.Sum;
			Test.Assert(funcThis(thisPair, 10) == 17);
			function int(Pair this, int add) funcThisDefault = => Pair.SumCdecl;
			Test.Assert(funcThisDefault(thisPair, 20) == 27);

			// The sret arg goes before a splatted 'this', but after one passed by pointer
			function [CallingConvention(.Cdecl)] Pair(Pair this) funcSwapped = => Pair.Swapped;
			pair = funcSwapped(thisPair);
			Test.Assert((pair.mA == 4) && (pair.mB == 3));
			function Pair(Pair this) funcSwappedDefault = => Pair.SwappedCdecl;
			pair = funcSwappedDefault(thisPair);
			Test.Assert((pair.mA == 4) && (pair.mB == 3));

			// A typed primitive 'this' is passed by value, but by pointer with Cdecl
			Shade shade = .Dark;
			function [CallingConvention(.Cdecl)] int(Shade this, int add) funcShade = => Shade.Code;
			Test.Assert(funcShade(shade, 3) == 23);
			function int(Shade this, int add) funcShadeDefault = => Shade.CodeCdecl;
			Test.Assert(funcShadeDefault(shade, 4) == 24);

			PairBias pairBias = scope .();
			function [CallingConvention(.Cdecl)] int(PairBias this, Pair p) funcMember = => PairBias.SumPair;
			Test.Assert(funcMember(pairBias, .(3, 4)) == 107);
		}
	}
}
