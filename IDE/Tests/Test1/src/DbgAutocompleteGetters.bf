#pragma warning disable 168

namespace IDETest
{
	class DbgAutocompleteGetters
	{
		static int sGetCount;

		class Counted
		{
			public int mValue = 7;

			// Counts every call, so a getter run by the debugger shows up in sGetCount
			public Counted Self
			{
				get
				{
					sGetCount++;
					return this;
				}
			}
		}

		public static void Test()
		{
			Counted counted = scope .();
			//AutocompleteGetters_Break
			// Called here so the getter is emitted. The break is on this line, before it runs
			int value = counted.Self.mValue;
		}
	}
}
