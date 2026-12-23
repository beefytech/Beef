using System;
using System.Threading;

namespace Tests
{
	// Dereferences constant addresses, which need real memory at those addresses
#if BF_PLATFORM_WINDOWS && BF_64_BIT
	class ConstAddresses
	{
		struct StructA
		{
			public int mA;
			public int mB;
			public int mC;
		}

		struct StructB
		{
			public char8* mStr;
			public int mA;
		}

		const int cSize = 4096;
		// Fits in the sign-extended 32 bits that an instruction can encode
		const int cLow = 0x21100000;
		// Fits in 32 bits, but would be sign-extended to a different address
		const int cMid = 0x91100000;
		const int cHigh = 0x7'1100'0000;

		[CLink, CallingConvention(.Stdcall)]
		static extern void* VirtualAlloc(void* address, int size, uint32 allocType, uint32 protect);
		[CLink, CallingConvention(.Stdcall)]
		static extern int32 VirtualFree(void* address, int size, uint32 freeType);

		[Intrinsic("atomic_or")]
		static extern int32 AtomicOr(int32* ptr, int32 val, Interlocked.AtomicOrdering ordering);
		[Intrinsic("atomic_cmpxchg")]
		static extern int32 AtomicCmpXChg(int32* ptr, int32 comparand, int32 val, Interlocked.AtomicOrdering ordering);

		static int GetInt(int val) => val;

		// Gives 'false' if something else already uses the address
		static bool Alloc(int address, out int* mem)
		{
			mem = (int*)VirtualAlloc((void*)address, cSize, 0x3000, 4);
			if (mem == (void*)address)
				return true;
			if (mem != null)
				VirtualFree(mem, 0, 0x8000);
			return false;
		}

		// 'mem' is the same address, but not as a constant
		static mixin Check(var cAddr, int* mem)
		{
			// Stores
			*(int32*)(void*)cAddr = 123;
			Test.Assert(*(int32*)mem == 123);
			*(uint8*)(void*)(cAddr + 5) = 45;
			Test.Assert(((uint8*)mem)[5] == 45);
			*(float*)(void*)cAddr = 1.5f;
			Test.Assert(*(float*)mem == 1.5f);
			*(int*)(void*)(cAddr + 8) = GetInt(67);
			Test.Assert(mem[1] == 67);

			// Loads, and both at once
			mem[0] = 40;
			Test.Assert(*(int*)(void*)cAddr == 40);
			*(int*)(void*)cAddr += 2;
			Test.Assert(mem[0] == 42);
			(*(int*)(void*)cAddr)++;
			Test.Assert(mem[0] == 43);
			*(int*)(void*)(cAddr + 16) = *(int*)(void*)cAddr;
			Test.Assert(mem[2] == 43);

			// Indexing
			int idx = GetInt(3);
			((int*)(void*)cAddr)[idx] = 89;
			Test.Assert(mem[3] == 89);
			Test.Assert(((int*)(void*)cAddr)[idx] == 89);
			((int*)(void*)cAddr)[4] = 90;
			Test.Assert(mem[4] == 90);
			((StructA*)(void*)cAddr)[idx].mC = 91;
			Test.Assert(mem[11] == 91);

			// Structs
			StructA structA = .() { mA = GetInt(1), mB = 2, mC = 3 };
			*(StructA*)(void*)cAddr = structA;
			Test.Assert((mem[0] == 1) && (mem[1] == 2) && (mem[2] == 3));
			mem[1] = 4;
			structA = *(StructA*)(void*)cAddr;
			Test.Assert((structA.mA == 1) && (structA.mB == 4) && (structA.mC == 3));
			*(StructA*)(void*)cAddr = .() { mA = 5, mB = 6, mC = 7 };
			Test.Assert((mem[0] == 5) && (mem[1] == 6) && (mem[2] == 7));
			*(StructB*)(void*)cAddr = .() { mStr = "Test", mA = 8 };
			Test.Assert((StringView(*(char8**)mem) == "Test") && (mem[1] == 8));
			*(StructA*)(void*)cAddr = default;
			Test.Assert((mem[0] == 0) && (mem[1] == 0) && (mem[2] == 0));

			// Intrinsics
			Internal.MemSet((void*)cAddr, 9, 40);
			Test.Assert((mem[4] == 0x0909090909090909) && (mem[5] == 0));
			mem[0] = 10;
			Internal.MemCpy((void*)(cAddr + 64), (void*)cAddr, 40);
			Test.Assert((mem[8] == 10) && (mem[12] == 0x0909090909090909));
			*(int32*)mem = 8;
			Test.Assert(AtomicOr((int32*)(void*)cAddr, 3, .Acquire) == 8);
			Test.Assert(AtomicCmpXChg((int32*)(void*)cAddr, 11, 12, .Acquire) == 11);
			Test.Assert(*(int32*)mem == 12);
		}

		[Test]
		static void TestLow()
		{
			if (!Alloc(cLow, var mem))
				return;
			Check!(cLow, mem);
			VirtualFree(mem, 0, 0x8000);
		}

		[Test]
		static void TestMid()
		{
			if (!Alloc(cMid, var mem))
				return;
			Check!(cMid, mem);
			VirtualFree(mem, 0, 0x8000);
		}

		[Test]
		static void TestHigh()
		{
			if (!Alloc(cHigh, var mem))
				return;
			Check!(cHigh, mem);
			VirtualFree(mem, 0, 0x8000);
		}
	}
#endif
}
