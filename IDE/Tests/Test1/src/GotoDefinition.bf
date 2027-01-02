#pragma warning disable 168

namespace IDETest
{
	class GotoDefinition
	{
		class ClassA
		{
			public mixin InstMixin(int a)
			{
				a
			}

			public mixin InstMixin(int a, int b)
			{
				a + b
			}
		}

		public static mixin MyMixin(int a)
		{
			MyMixin!(a, 123);
		}

		public static mixin MyMixin(int a, int b)
		{
		}

		public static mixin MyMixin(float a)
		{
		}

		public static void MyMethod(int a)
		{
		}

		public static void MyMethod(int a, int b)
		{
		}

		public static void Test()
		{
			MyMixin!(1);
			MyMixin!(2, 3);
			MyMixin!(4.0f);
			GotoDefinition.MyMixin!(5, 6);
			MyMethod(7, 8);

			ClassA ca = scope .();
			int val = ca.InstMixin!(9);
			val = ca.InstMixin!(10, 11);
		}
	}
}
