using System;
using System.Collections;

namespace Tests
{
	class SizedArrays
	{
		struct StructA
		{
			public int32 mA;
			public int8 mB;
		}

		class ClassA
		{
			public static int operator<=>(Self lhs, Self rhs)
			{
				return 0;
			}
		}

		public static int[8] iArr = .(123, 234, 345, );
		public static int[?] iArr2 = .(12, 23, 34);

		[Test]
		static void TestBasics()
		{
			int[3][2] val0 = .((1, 2), (3, 4), (5, 6));
			Test.Assert(sizeof(decltype(val0)) == sizeof(int)*6);

			Test.Assert(val0[0][0] == 1);
			Test.Assert(val0[0][1] == 2);
			Test.Assert(val0[1][0] == 3);

			int[2] val1 = .(7, 8);
			val0[1] = val1;

			int[3][2] val2 = .((1, 2), (7, 8), (5, 6));
			Test.Assert(val0 == val2);
			val2[0][0] = 9;
			Test.Assert(val0 != val2);
			Test.Assert(val2[1] == val1);

			int[?] val3 = .(9, 10);
			Test.Assert(val3[0] == 9);

			var val4 = int[?](11, 12);
			Test.Assert(val4[0] == 11);

			ClassA ca0 = scope .();
			ClassA ca1 = scope .();
			Test.Assert(ClassA[2](ca0, ca0) == ClassA[2](ca1, ca1));
			ClassA[2] caArr0 = .(ca0, ca0);
			ClassA[2] caArr1 = .(ca1, ca1);
			Test.Assert(caArr0 == caArr1);

			Span<int> span = val1;
			Test.Assert(span[0] == 7);
			Test.Assert(span[1] == 8);
		}

		[Test]
		static void TestStatic()
		{
			Test.Assert(iArr[0] == 123);
			Test.Assert(iArr[1] == 234);
			Test.Assert(iArr[2] == 345);
			Test.Assert(iArr[3] == 0);

			iArr[0] += 1000;
			iArr[1] += 2000;
			iArr[2] += 3000;
			iArr[3] += 4000;

			Test.Assert(iArr[0] == 1123);
			Test.Assert(iArr[1] == 2234);
			Test.Assert(iArr[2] == 3345);
			Test.Assert(iArr[3] == 4000);

			StructA[2] arr0 = default;
			StructA[2] arr1 = default;
			Test.Assert(arr0 == arr1);
			arr0[1].mA = 1;
			Test.Assert(arr0 != arr1);

			StructA[20] arr2 = default;
			StructA[20] arr3 = default;
			Test.Assert(arr2 == arr3);
			arr2[1].mA = 1;
			Test.Assert(arr2 != arr3);
		}

		static int SumAll<T>(T items) where T : IEnumerable<int>
		{
			int sum = 0;
			for (let item in items.GetEnumerator())
				sum += item;
			return sum;
		}

		// Calling a method on a zero-length array copies it into its SizedArray wrapper, but a zero-length value has no
		//  IR value to copy: the store referenced an unrelated symbol (a link error) or crashed the compiler
		static mixin CheckZeroLengthArrayCalls()
		{
			int[0] empty = .();
			Test.Assert(SumAll(empty) == 0);
			List<int> list = scope .();
			list.AddRange(empty);
			Test.Assert(list.Count == 0);

			int[2] two = .(3, 4);
			Test.Assert(SumAll(two) == 7);
		}

		[Test]
		public static void TestZeroLengthArrayCalls()
		{
			CheckZeroLengthArrayCalls!();
		}

		[Test, Optimize]
		public static void TestZeroLengthArrayCallsOptimized()
		{
			CheckZeroLengthArrayCalls!();
		}

		struct EmptyElement
		{
			public int GetOne() => 1;
		}

		// An empty struct element has no storage, but foreach over a sized array of them stored each element into the
		//  missing loop variable, a null address that crashed the compiler
		static mixin CheckEmptyElementForeach()
		{
			EmptyElement[3] elements = default;
			int count = 0;
			for (let element in elements)
				count += element.GetOne();
			for (var element in elements)
				count += element.GetOne();
			Test.Assert(count == 6);
		}

		[Test]
		public static void TestEmptyElementForeach()
		{
			CheckEmptyElementForeach!();
		}

		[Test, Optimize]
		public static void TestEmptyElementForeachOptimized()
		{
			CheckEmptyElementForeach!();
		}

		// A non-mutating method takes its SizedArray wrapper by value, which ARM64 passes in whole registers. A size
		//  that doesn't fill them is first copied into a padded temporary, and that copy loaded the wrapper as a whole
		//  while it was only declared in this module, which failed with "Broken module found"
		static mixin CheckPaddedLoweredArrayCalls()
		{
			uint16[3] arr6 = .(1, 2, 3);
			Test.Assert(arr6.Contains(3));
			Test.Assert(!arr6.Contains(4));
			Test.Assert(arr6.IndexOf(2) == 1);

			uint8[5] arr5 = .(1, 2, 3, 4, 5);
			Test.Assert(arr5.Contains(5));
			Test.Assert(!arr5.Contains(6));

			uint8[7] arr7 = .(1, 2, 3, 4, 5, 6, 7);
			Test.Assert(arr7.IndexOf(7) == 6);
			Test.Assert(arr7.IndexOf(8) == -1);

			// Two registers, the second one partly filled
			uint32[3] arr12 = .(10, 11, 12);
			Test.Assert(arr12.Contains(12));
			Test.Assert(!arr12.Contains(13));

			uint8[15] arr15 = .(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15);
			Test.Assert(arr15.IndexOf(15) == 14);
			Test.Assert(!arr15.Contains(16));
		}

		[Test]
		public static void TestPaddedLoweredArrayCalls()
		{
			CheckPaddedLoweredArrayCalls!();
		}

		[Test, Optimize]
		public static void TestPaddedLoweredArrayCallsOptimized()
		{
			CheckPaddedLoweredArrayCalls!();
		}
	}
}
