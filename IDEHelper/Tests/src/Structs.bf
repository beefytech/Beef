#pragma warning disable 168

using System;
using System.Collections;

namespace Tests
{
	class Structs
	{
		struct StructA
		{

		}

		struct StructB
		{
			public int mA;
			public int mB;

			public this()
			{
				mA = 0;
				mB = 0;
			}

			public this(int a, int b)
			{
				mA = a;
				mB = b;
			}

			public int GetA() => mA;
		}

		struct StructC
		{
			public int8 mA;
			public int32 mB;
			public int8 mC;

			public int A
			{
				get mut
				{
					return mA;
				}
			}

			public int B
			{
				get
				{
					return mB;
				}
			}
		}

		[Ordered]
		struct StructD
		{
			int8 mA;
			int32 mB;
			int8 mC;
		}

		[CRepr]
		struct StructE
		{
			int8 mA;
			int32 mB;
			int8 mC;
		}

		[CRepr]
		struct Color
		{
			public uint8 mR, mG, mB, mA;

			public uint8 R
			{
				get mut
				{
					return mR;
				}
			}

			public uint8 G
			{
				get
				{
					return mG;
				}
			}
		}

		struct StructF : StructC
		{
			int8 mD;
		}

		struct StructG : StructD
		{
			int8 mD;
		}

		struct StructH : StructE
		{
			int8 mD;
		}

		[CRepr]
		struct StructI : StructE
		{
			int8 mD;
		}

		[Packed]
		struct StructJ
		{
			int8 mA;
			int32 mB;
		}

		struct StructK
		{
			Dictionary<int, StructK> dict;
		}

		struct StructL : this(int a, int b);

		struct StructM : this(readonly int a, readonly int b)
		{
			public int c;
			this
			{
				c = 100;
			}
		}

		public struct StructN
		{
			public int mA = 123;
		}

		public struct StructO
		{
			public StructN mA;
		}

		public static StructN GetStructN()
		{
			var sn = StructN();
			var so = scope StructO();
			so.mA = sn;
			return sn;
		}

		public struct StructS
		{
			public int mA = 123;
			public static StructS* sPtr;

			public this()
			{
				sPtr = &this;
			}
		}

		public struct StructT
		{
			public int mA = 234;
			public int mB = ?;
			public StructS mS = .();

			public this()
			{
				mB++;
			}
		}

		[Test]
		static void TestBasics()
		{
			Test.Assert(sizeof(StructA) == 0);

			StructB sb0 = .(1, 2);
			StructB sb1;
			sb1.mA = 1;
			sb1.mB = 2;
			Test.Assert(sb0 == sb1);

			sb0 = StructB { mA = 2 };
			Test.Assert(sb0.mA == 2);
			Test.Assert(sb0.mB == 0);

			sb0 = .{ mA = 3, mB = 4 };
			Test.Assert(sb0.mA == 3);
			Test.Assert(sb0.mB == 4);

			StructB sb2;
			sb2.this(100, 200);
			Test.Assert(sb2.GetA() == 100);

			StructL sl = .(12, 23);
			Test.Assert(sl.a == 12);
			Test.Assert(sl.b == 23);

			StructM sm = .(12, 23);
			[IgnoreErrors]
			{
				sm.a += 100;
				sm.b += 100;
				sm.c += 100;
			}
			Test.Assert(sm.a == 12);
			Test.Assert(sm.b == 23);
			Test.Assert(sm.c == 200);

			StructN sn = GetStructN();
			Test.Assert(sn.mA == 123);

			List<StructD> list = scope .();
			for (int i < 10)
				list.Add(default);
			var ptr0 = &list[0];
			var ptr9 = &list[9];

			int count = ptr9 - ptr0;
			Test.Assert(count == 9);

			var ptr9B = ptr0 + 9;
			count = ptr9B - ptr0;
			Test.Assert(ptr9 == ptr9B);
			Test.Assert(count == 9);

			StructT st = .();
			Test.Assert(&st.mS == StructS.sPtr);

			st.mB = 300;
			st.this();
			Test.Assert(&st.mS == StructS.sPtr);
			Test.Assert(st.mB == 301);
		}

		[Align(16)]
		struct StructP
		{
			int32 mA;
			[Align(8)]
			int8 mB;
		}

		[Align(16), Ordered]
		struct StructQ
		{
			int32 mA;
			[Align(8)]
			int8 mB;
		}

		[Packed(2), Ordered]
		struct StructR
		{
			int8 mA;
			int32 mB;
		}

		[Align(alignof(T))]
		struct StructG<T>
		{
			int8 mA;
		}

		[Align(CVal)]
		struct StructV<CVal> where CVal : const int
		{
			int8 mA;
		}
		

		[Test]
		static void TestLayouts()
		{
			Test.Assert(sizeof(StructC) == 6);
			Test.Assert(alignof(StructC) == 4);
			Test.Assert(strideof(StructC) == 8);

			Test.Assert(sizeof(StructD) == 9);
			Test.Assert(alignof(StructD) == 4);
			Test.Assert(strideof(StructD) == 12);

			Test.Assert(sizeof(StructE) == 12);
			Test.Assert(alignof(StructE) == 4);
			Test.Assert(strideof(StructE) == 12);

			Test.Assert(sizeof(StructF) == 7);
			Test.Assert(alignof(StructF) == 4);
			Test.Assert(strideof(StructF) == 8);

			Test.Assert(sizeof(StructG) == 10);
			Test.Assert(alignof(StructG) == 4);
			Test.Assert(strideof(StructG) == 12);

			Test.Assert(sizeof(StructH) == 13);
			Test.Assert(alignof(StructH) == 4);
			Test.Assert(strideof(StructH) == 16);

			Test.Assert(sizeof(StructI) == 16);
			Test.Assert(alignof(StructI) == 4);
			Test.Assert(strideof(StructI) == 16);

			Test.Assert(sizeof(StructJ) == 5);
			Test.Assert(alignof(StructJ) == 1);
			Test.Assert(strideof(StructJ) == 5);

			Test.Assert(sizeof(StructP) == 8);
			Test.Assert(alignof(StructP) == 16);
			Test.Assert(strideof(StructP) == 16);

			Test.Assert(sizeof(StructQ) == 9);
			Test.Assert(alignof(StructQ) == 16);
			Test.Assert(strideof(StructQ) == 16);

			Test.Assert(sizeof(StructR) == 6);
			Test.Assert(alignof(StructR) == 2);
			Test.Assert(strideof(StructR) == 6);

			Test.Assert(sizeof(StructG<int32>) == 1);
			Test.Assert(alignof(StructG<int32>) == 4);
			Test.Assert(strideof(StructG<int32>) == 4);

			Test.Assert(sizeof(StructV<const 16>) == 1);
			Test.Assert(alignof(StructV<const 16>) == 16);
			Test.Assert(strideof(StructV<const 16>) == 16);

		}

		public int Test<T>(T val)
		{
			return 11;
		}

		static int Test<T, T2>(T val) where T : Span<T2>
		{
			return 22;
		}

		[Test]
		static void TestStringView()
		{
			StringView sv = "Hey";
			Span<char8> span = sv;
			Test.Assert(Test(sv) == 22);
		}

		[Test]
		static void TestProperties()
		{
			StructC sc = .();
			sc.mA = 11;
			sc.mB = 22;
			sc.mC = 33;
			Test.Assert(sc.A == 11);
			Test.Assert(sc.B == 22);

			Color clr;
			clr.mR = 10;
			clr.mG = 20;
			clr.mB = 30;
			clr.mA = 40;
			Test.Assert(clr.R == 10);
			Test.Assert(clr.G == 20);
		}

		struct SplitStruct : this(int32 mA, float mB)
		{
			int16 mC = 123;
		}

		[Test]
		static void TestSplitList()
		{
			SplitList<SplitStruct> sl = scope .();
			sl.Add(.(1, 2));
			sl.Add(.(3, 4));

			Test.Assert(sl[0].mA == 1);
			Test.Assert(sl[0].mB == 2);
			Test.Assert(sl[0].mC == 123);
			Test.Assert(sl[1].mA == 3);
			Test.Assert(sl[1].mB == 4);
			Test.Assert(sl[1].mC == 123);
			Test.Assert(sl.Data.mA[0] == 1);
			Test.Assert(sl.Data.mA[1] == 3);
			Test.Assert(sl.Data.mB[0] == 2);
			Test.Assert(sl.Data.mB[1] == 4);
			Test.Assert(sl.Data.mC[0] == 123);
			Test.Assert(sl.Data.mC[1] == 123);

			SplitStruct s = sl[0];
			Test.Assert(s == .(1, 2));

			for (var entry in sl)
			{
				Test.Assert(entry.mA == @entry.Index * 2 + 1);
			}
		}

		// Four floats lower to two registers, but a CRepr 'this' is always passed by pointer. Calls used to
		//  count 'this' as two arguments when placing attributes, shifting every later one by one argument
		[CRepr]
		struct CReprQuad
		{
			public float mX, mY, mZ, mW;

			public this(float x, float y, float z, float w)
			{
				mX = x;
				mY = y;
				mZ = z;
				mW = w;
			}

			[NoInline]
			public CReprQuad Lerp(in CReprQuad target, float t)
			{
				return .(mX + (target.mX - mX) * t, mY + (target.mY - mY) * t, mZ + (target.mZ - mZ) * t, mW + (target.mW - mW) * t);
			}

			[NoInline]
			public float Dot3(in CReprQuad a, in CReprQuad b)
			{
				return mX * a.mX * b.mX + mY * a.mY * b.mY + mZ * a.mZ * b.mZ + mW * a.mW * b.mW;
			}

			[NoInline]
			public float Scale(float t, bool negate)
			{
				return negate ? -mX * t : mX * t;
			}

			[NoInline]
			public void LerpTo(in CReprQuad target, float t) mut
			{
				this = Lerp(target, t);
			}
		}

		[Test]
		static void TestCReprThisCalls()
		{
			CReprQuad a = .(0, 0, 0, 1);
			CReprQuad b = .(1, 0, 0, 0);
			CReprQuad c = a.Lerp(b, 0.25f);
			Test.Assert((c.mX == 0.25f) && (c.mW == 0.75f));

			CReprQuad d = .(2, 3, 5, 7);
			Test.Assert(d.Dot3(.(1, 2, 3, 4), .(4, 3, 2, 1)) == 2*1*4 + 3*2*3 + 5*3*2 + 7*4*1);
			Test.Assert(d.Scale(1.5f, false) == 3);
			Test.Assert(d.Scale(1.5f, true) == -3);

			a.LerpTo(b, 0.5f);
			Test.Assert((a.mX == 0.5f) && (a.mW == 0.5f));
		}

		// A NoSplat method's 'this' has reference semantics, so calls pass it by pointer. The definition used to lower
		//  it anyway when the type lowers to a register, so calls failed to compile (or crashed the compiler with no params)
		interface INoSplatSum
		{
			int Sum();
		}

		// Too many fields to splat, but 8 bytes, so it lowers to a register
		struct NoSplatQuad : INoSplatSum
		{
			public int16 mA, mB, mC, mD;

			[NoInline, NoSplat]
			public int Sum() => mA + mB * 10 + mC * 100 + mD * 1000;

			[NoInline, NoSplat]
			public int SumScaled(int scale, NoSplatQuad other) => Sum() * scale + other.mA;

			[NoInline, NoSplat, UseLLVM]
			public int SumLLVM() => mA + mB * 10 + mC * 100 + mD * 1000;

			[NoInline, NoSplat, UseLLVM]
			public int SumScaledLLVM(int scale, NoSplatQuad other) => SumLLVM() * scale + other.mA;
		}

		// Two int64s lower to two registers on SysV
		struct NoSplatPair
		{
			public int64 mA, mB;

			[NoInline, NoSplat]
			public int64 Sum(int64 x) => mA + mB * 10 + x;

			[NoInline, NoSplat, UseLLVM]
			public int64 SumLLVM(int64 x) => mA + mB * 10 + x;
		}

		struct NoSplatMeters : int32
		{
			[NoInline, NoSplat]
			public int32 Doubled() => (int32)this * 2;

			[NoInline, NoSplat, UseLLVM]
			public int32 DoubledLLVM() => (int32)this * 2;
		}

		static int16 sNoSplatZero = 0;

		[Test]
		static void TestNoSplatThis()
		{
			NoSplatQuad q = .() { mA = 1, mB = 2, mC = 3, mD = 4 + sNoSplatZero };
			Test.Assert(q.Sum() == 4321);
			Test.Assert(q.SumScaled(2, q) == 8643);
			Test.Assert(q.SumLLVM() == 4321);
			Test.Assert(q.SumScaledLLVM(2, q) == 8643);

			INoSplatSum boxed = scope box q;
			Test.Assert(boxed.Sum() == 4321);

			delegate int() dlg = scope => q.Sum;
			Test.Assert(dlg() == 4321);

			NoSplatPair p = .() { mA = 1, mB = 2 + sNoSplatZero };
			Test.Assert(p.Sum(100) == 121);
			Test.Assert(p.SumLLVM(100) == 121);

			NoSplatMeters m = (NoSplatMeters)(21 + sNoSplatZero);
			Test.Assert(m.Doubled() == 42);
			Test.Assert(m.DoubledLLVM() == 42);
		}

		struct PaddedStruct6
		{
			public uint16[3] mVals;

			public uint16 GetLast() => mVals[2];
		}

		struct PaddedStruct12
		{
			public uint32[3] mVals;

			public uint32 GetLast() => mVals[2];
		}

		// Holds the values in another class, so the tests only reach the structs through a pointer
		class PaddedStructHolder
		{
			public static PaddedStruct6 sVal6 = .() { mVals = .(1, 2, 3) };
			public static PaddedStruct6* sPtr6 = &sVal6;
			public static PaddedStruct12 sVal12 = .() { mVals = .(10, 11, 12) };
			public static PaddedStruct12* sPtr12 = &sVal12;
		}

		// ARM64 passes these in whole registers, which they don't fill, so 'this' is first copied into a padded temporary.
		//  That copy failed with "Broken module found" when the struct was only declared in the calling module. Don't use
		//  the structs by value in this class, since that would define them here and hide the problem
		static mixin CheckPaddedStructThis()
		{
			Test.Assert(PaddedStructHolder.sPtr6.GetLast() == 3);
			Test.Assert(PaddedStructHolder.sPtr12.GetLast() == 12);
		}

		[Test]
		static void TestPaddedStructThis()
		{
			CheckPaddedStructThis!();
		}

		[Test, Optimize]
		static void TestPaddedStructThisOptimized()
		{
			CheckPaddedStructThis!();
		}
	}
}
