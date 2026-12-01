#pragma warning disable 168

using System;

namespace Tests
{
	class Functions
	{
		class ClassA
		{
			public int mA = 123;

			public int GetA(float f)
			{
				return mA + (int)f;
			}

			public virtual int GetB(float f)
			{
				return mA + (int)f + 1000;
			}

			public Result<void> CheckThis(ClassA expected)
			{
				Test.Assert(this === expected);
				return .Ok;
			}

			public int GetT<T>(T val) where T : var
			{
				return mA + (int)val;
			}
		}

		class ClassB : ClassA
		{
			public override int GetB(float f)
			{
				return mA + (int)f + 2000;
			}
		}

		class ClassC : ClassB
		{
			public int GetC(float f) => mA + (int)f + 3000;
			public int BindInherited() => CallBound(this, => GetA);
			public int BindInheritedVirtual() => CallBound(this, => GetB);
		}

		static int CallBound<T>(T target, function int(T this, float f) method) where T : class
		{
			return method(target, 100.0f);
		}

		struct StructA
		{
			int mA = 123;
			int mB = 234;

			public this()
			{

			}

			public this(int a, int b)
			{
				mA = a;
				mB = b;
			}

			public int GetA(float f)
			{
				return mA + mB*100 + (int)f;
			}

			public int GetA2(float f) mut
			{
				return mA + mB*100 + (int)f;
			}

			public StructA GetA3(float f)
			{
				StructA sa;
				sa.mA = mA + 1000;
				sa.mB = mB + 2000 + (int)f;
				return sa;
			}

			public StructA GetA4(float f) mut
			{
				StructA sa;
				sa.mA = mA + 1000;
				sa.mB = mB + 2000 + (int)f;
				return sa;
			}
		}

		struct StructD : StructA
		{
			public int GetD(float f) => (int)f;
		}

		struct StructB
		{
			function StructB Func(StructB this, float f);
			function StructB FuncMut(mut StructB this, float f);

			int mA = 123;
			int mB = 234;
			int mC = 345;

			public this()
			{

			}

			public this(int a, int b, int c)
			{
				mA = a;
				mB = b;
				mC = c;
			}

			public int GetA(float f)
			{
				return mA + mB*100 + (int)f;
			}

			public int GetA2(float f) mut
			{
				return mA + mB*100 + (int)f;
			}

			public StructB GetA3(float f)
			{
				StructB sb;
				sb.mA = mA + 1000;
				sb.mB = mB + 2000 + (int)f;
				sb.mC = mC + 3000;
				return sb;
			}

			public StructB GetA4(float f) mut
			{
				StructB sb;
				sb.mA = mA + 1000;
				sb.mB = mB + 2000 + (int)f;
				sb.mC = mC + 3000;
				return sb;
			}

			public static void Test()
			{
				StructB sb = .();

				Func func0 = => GetA3;
				Test.Assert(func0(sb, 100.0f) == .(1123, 2334, 3345));
				function StructB (StructB this, float f) func1 = => GetA3;

				Test.Assert(func0 == func1);
				func0 = func1;

				FuncMut func2 = => GetA4;
				Test.Assert(func2(sb, 100.0f) == .(1123, 2334, 3345));
				function StructB (mut StructB this, float f) func3 = => GetA4;
			}
		}

		[CRepr]
		struct StructCRepr
		{
			public int32 something = 1;

			bool Run() => something == 1;

			public static void Test()
			{
				StructCRepr sc = .();
				function bool(StructCRepr this) func = => Run;

				Test.Assert(func(sc));
			}
		}

		interface ITest
		{
			void TestFunc();
			static void Func();
		}

		class ClassC<T> where T : ITest
		{
			static function void() func = => T.Func;

			public static void Test()
			{
				func();
			}
		}

		class Zoop : ITest
		{
			public static int sVal;

			public void TestFunc() => Func();

			public static void Func()
			{
				sVal = 123;
			}

			public static void TestDefer()
			{
				function void() func = => Func;
				if (func != null)
					defer:: func.Invoke();
			}

			public static void TestIFaceDefer()
			{
				ITest itest = scope Zoop();
				defer itest.TestFunc();
			}
		}

		public static int UseFunc0<T>(function int (T this, float f) func, T a, float b)
		{
			return func(a, b);
		}

		public static int UseFunc1<T>(function int (mut T this, float f) func, mut T a, float b)
		{
			return func(a, b);
		}

		[Test]
		public static void TestInstanceResultReturn()
		{
			ClassA ca = scope ClassA();
			function Result<void> (ClassA this, ClassA expected) func = => ClassA.CheckThis;
			Test.Assert(func(ca, ca) case .Ok);
		}

		struct RetBig
		{
			public int64 mA;
			public int64 mB;
		}

		struct RetSmall
		{
			public int32 mA;
			public int32 mB;
		}

		class RetHolder
		{
			public int mVal = 7;

			public RetBig GetBig(int64 x) => .() { mA = mVal, mB = x };
			public RetSmall GetSmall(int32 x) => .() { mA = (int32)mVal, mB = x };
		}

		// Four fields, so not splattable
		struct RetWide
		{
			public int32 mA, mB, mC, mD;

			public RetBig GetBig(int64 x) => .() { mA = mA + mD, mB = x };
		}

		// A function with an explicit 'this' must pass the struct-return pointer after 'this', as the instance method
		//  takes it. Optimized code calls the known target directly, so the call must match the method's signature
		static mixin CheckInstanceStructReturns()
		{
			RetHolder holder = scope .();
			function RetBig (RetHolder this, int64 x) getBig = => RetHolder.GetBig;
			RetBig big = getBig(holder, 42);
			Test.Assert((big.mA == 7) && (big.mB == 42));
			function RetSmall (RetHolder this, int32 x) getSmall = => RetHolder.GetSmall;
			RetSmall small = getSmall(holder, 42);
			Test.Assert((small.mA == 7) && (small.mB == 42));

			RetWide wide = .() { mA = 1, mB = 2, mC = 3, mD = 4 };
			function RetBig (RetWide this, int64 x) getWideBig = => RetWide.GetBig;
			RetBig wideBig = getWideBig(wide, 42);
			Test.Assert((wideBig.mA == 5) && (wideBig.mB == 42));
		}

		[Test]
		public static void TestInstanceStructReturns()
		{
			CheckInstanceStructReturns!();
		}

		[Test, UseLLVM]
		public static void TestInstanceStructReturnsLLVM()
		{
			CheckInstanceStructReturns!();
		}

		[Test, Optimize]
		public static void TestInstanceStructReturnsOptimized()
		{
			CheckInstanceStructReturns!();
		}

		[Test]
		public static void TestInheritedThis()
		{
			ClassB cb = scope ClassB();
			function int (ClassB this, float f) funcB = => ClassA.GetA;
			Test.Assert(funcB(cb, 100.0f) == 223);

			ClassC cc = scope ClassC();
			function int (ClassC this, float f) funcC = => ClassA.GetA;
			Test.Assert(funcC(cc, 100.0f) == 223);
			Test.Assert(CallBound(cc, => cc.GetA) == 223);
			Test.Assert(cc.BindInherited() == 223);

			function int (ClassB this, float f) funcVirtualB = => ClassA.GetB;
			Test.Assert(funcVirtualB(cb, 100.0f) == 1223);
			function int (ClassC this, float f) funcVirtualC = => ClassB.GetB;
			Test.Assert(funcVirtualC(cc, 100.0f) == 2223);
			Test.Assert(cc.BindInheritedVirtual() == 2223);
			Test.Assert(CallBound(cc, => cc.GetB) == 2223);

			function int (ClassA this, float f) funcA = => ClassA.GetA;
			Test.Assert(!
				[IgnoreErrors(true)]
				{
					funcA = => ClassC.GetC;
					true
				});

			ClassA ca = scope ClassA();
			Test.Assert(!
				[IgnoreErrors(true)]
				{
					CallBound(ca, => ClassC.GetC);
					true
				});

			function int (StructA this, float f) funcStruct = => StructA.GetA;
			Test.Assert(!
				[IgnoreErrors(true)]
				{
					funcStruct = => StructD.GetD;
					true
				});

			function void (ITest this) funcInterface = null;
			Test.Assert(!
				[IgnoreErrors(true)]
				{
					funcInterface = => Zoop.TestFunc;
					true
				});

			// A function value converts the same way a method bind does
			function int (ClassA this, float f) funcBaseA = => ClassA.GetA;
			function int (ClassB this, float f) funcFromBase = funcBaseA;
			Test.Assert(funcFromBase(cb, 100.0f) == 223);
			function int (ClassC this, float f) funcFromBaseC = (function int (ClassC this, float f))funcBaseA;
			Test.Assert(funcFromBaseC(cc, 100.0f) == 223);
			Test.Assert(CallBound(cc, funcBaseA) == 223);

			Test.Assert(!
				[IgnoreErrors(true)]
				{
					funcBaseA = funcFromBase;
					true
				});

			function int (StructD this, float f) funcStructD = null;
			Test.Assert(!
				[IgnoreErrors(true)]
				{
					funcStructD = (function int (StructD this, float f))funcStruct;
					true
				});

			// Like an explicit downcast, an explicit cast lets a function take a base 'this' type. The caller is then responsible
			//  for only passing a 'this' of the method's type
			function int (ClassA this, float f) funcExplicitA = (.)=> ClassC.GetC;
			Test.Assert(funcExplicitA(cc, 100.0f) == 3223);
			funcExplicitA = (function int (ClassA this, float f))=> ClassC.GetC;
			Test.Assert(funcExplicitA(cc, 100.0f) == 3223);
			function int (ClassC this, float f) funcDerivedC = => ClassC.GetC;
			funcExplicitA = (.)funcDerivedC;
			Test.Assert(funcExplicitA(cc, 100.0f) == 3223);

			Zoop.sVal = 0;
			funcInterface = (.)=> Zoop.TestFunc;
			funcInterface(scope Zoop());
			Test.Assert(Zoop.sVal == 123);

			// The types must still be related
			function int (Zoop this, float f) funcZoop = null;
			Test.Assert(!
				[IgnoreErrors(true)]
				{
					funcExplicitA = (.)funcZoop;
					true
				});

			// Value types still need an exact match
			Test.Assert(!
				[IgnoreErrors(true)]
				{
					funcStruct = (.)=> StructD.GetD;
					true
				});
			Test.Assert(!
				[IgnoreErrors(true)]
				{
					funcStruct = (function int (StructA this, float f))funcStructD;
					true
				});
		}

		[Test]
		public static void TestBasics()
		{
			ClassA ca = scope ClassA();
			ClassA ca2 = scope ClassB();

			StructA sa = .();
			StructB sb = .();

			function int (ClassA this, float f) func0 = => ca.GetA;
			function int (ClassA this, float) func0b = func0;
			Test.Assert(func0(ca, 100.0f) == 223);
			func0 = => ca.GetT<float>;
			Test.Assert(func0(ca, 100.0f) == 223);

			func0 = => ca.GetB;
			Test.Assert(func0(ca, 100.0f) == 1223);
			func0 = => ca2.GetB;
			Test.Assert(func0(ca, 100.0f) == 2223);
			func0 = => ClassA.GetB;
			Test.Assert(func0(ca, 100.0f) == 1223);
			Test.Assert(!
				[IgnoreErrors(true)]
				{
					func0 = => ClassB.GetB;
					true
				});

			func0 = => ca.GetA;

			function int (StructA this, float f) func1 = => sa.GetA;
			var func1b = func1;
			Test.Assert(func1(sa, 100.0f) == 23623);
			Test.Assert(!
				[IgnoreErrors(true)]
				{
					func1b = => sb.GetA;
					true
				});

			function int (mut StructA this, float f) func2 = => sa.GetA2;
			Test.Assert(func2(sa, 100.0f) == 23623);

			function StructA (StructA this, float f) func3 = => sa.GetA3;
			Test.Assert(func3(sa, 100.0f) == .(1123, 2334));

			function StructA (mut StructA this, float f) func4 = => sa.GetA4;
			Test.Assert(func4(sa, 100.0f) == .(1123, 2334));

			StructB.Test();

			Test.Assert(UseFunc0(func0, ca, 100.0f) == 223);
			Test.Assert(UseFunc0(func1, sa, 100.0f) == 23623);
			Test.Assert(!
				[IgnoreErrors(true)]
				{
					UseFunc0(func2, sa, 100.0f);
					true
				});

			StructCRepr.Test();

			ClassC<Zoop>.Test();
			Test.Assert(Zoop.sVal == 123);

			Zoop.sVal = 0;
			Zoop.TestDefer();
			Test.Assert(Zoop.sVal == 123);

			Zoop.sVal = 0;
			Zoop.TestIFaceDefer();
			Test.Assert(Zoop.sVal == 123);
		}

		// Weights each argument by its position, so one that arrives wrong or out of place changes the result
		static int ManyArgs(
			int a0, int a1, int a2, int a3, int a4, int a5, int a6, int a7, int a8, int a9,
			int a10, int a11, int a12, int a13, int a14, int a15, int a16, int a17, int a18, int a19,
			int a20, int a21, int a22, int a23, int a24, int a25, int a26, int a27, int a28, int a29,
			int a30, int a31, int a32, int a33, int a34, int a35, int a36, int a37, int a38, int a39,
			int a40, int a41, int a42, int a43, int a44, int a45, int a46, int a47, int a48, int a49,
			int a50, int a51, int a52, int a53, int a54, int a55, int a56, int a57, int a58, int a59,
			int a60, int a61, int a62, int a63, int a64, int a65, int a66, int a67, int a68, int a69)
		{
			return
				a0 * 1 + a1 * 2 + a2 * 3 + a3 * 4 + a4 * 5 + a5 * 6 + a6 * 7 + a7 * 8 + a8 * 9 + a9 * 10 +
				a10 * 11 + a11 * 12 + a12 * 13 + a13 * 14 + a14 * 15 + a15 * 16 + a16 * 17 + a17 * 18 + a18 * 19 + a19 * 20 +
				a20 * 21 + a21 * 22 + a22 * 23 + a23 * 24 + a24 * 25 + a25 * 26 + a26 * 27 + a27 * 28 + a28 * 29 + a29 * 30 +
				a30 * 31 + a31 * 32 + a32 * 33 + a33 * 34 + a34 * 35 + a35 * 36 + a36 * 37 + a37 * 38 + a38 * 39 + a39 * 40 +
				a40 * 41 + a41 * 42 + a42 * 43 + a43 * 44 + a44 * 45 + a45 * 46 + a46 * 47 + a47 * 48 + a48 * 49 + a49 * 50 +
				a50 * 51 + a51 * 52 + a52 * 53 + a53 * 54 + a54 * 55 + a55 * 56 + a56 * 57 + a57 * 58 + a58 * 59 + a59 * 60 +
				a60 * 61 + a61 * 62 + a62 * 63 + a63 * 64 + a64 * 65 + a65 * 66 + a66 * 67 + a67 * 68 + a68 * 69 + a69 * 70;
		}

		// With 'this', its constructor takes 65 arguments
		struct ManyFields : this(
			int8 f0, int8 f1, int8 f2, int8 f3, int8 f4, int8 f5, int8 f6, int8 f7, int8 f8, int8 f9, int8 f10,
			int8 f11, int8 f12, int8 f13, int8 f14, int8 f15, int8 f16, int8 f17, int8 f18, int8 f19, int8 f20, int8 f21,
			int8 f22, int8 f23, int8 f24, int8 f25, int8 f26, int8 f27, int8 f28, int8 f29, int8 f30, int8 f31, int8 f32,
			int8 f33, int8 f34, int8 f35, int8 f36, int8 f37, int8 f38, int8 f39, int8 f40, int8 f41, int8 f42, int8 f43,
			int8 f44, int8 f45, int8 f46, int8 f47, int8 f48, int8 f49, int8 f50, int8 f51, int8 f52, int8 f53, int8 f54,
			int8 f55, int8 f56, int8 f57, int8 f58, int8 f59, int8 f60, int8 f61, int8 f62, int8 f63);

		[Test]
		public static void TestManyArgs()
		{
			// Argument indices from 64 on take two bytes in the IR stream (issue #2634)
			Test.Assert(ManyArgs(
				1000, 1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008, 1009, 1010, 1011, 1012, 1013,
				1014, 1015, 1016, 1017, 1018, 1019, 1020, 1021, 1022, 1023, 1024, 1025, 1026, 1027,
				1028, 1029, 1030, 1031, 1032, 1033, 1034, 1035, 1036, 1037, 1038, 1039, 1040, 1041,
				1042, 1043, 1044, 1045, 1046, 1047, 1048, 1049, 1050, 1051, 1052, 1053, 1054, 1055,
				1056, 1057, 1058, 1059, 1060, 1061, 1062, 1063, 1064, 1065, 1066, 1067, 1068, 1069) == 2599310);

			ManyFields manyFields = .(
				0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
				32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63);
			Test.Assert((manyFields.f0 == 0) && (manyFields.f62 == 62) && (manyFields.f63 == 63));
		}
	}
}
