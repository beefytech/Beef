using System;

#pragma warning disable 168

namespace IDETest
{
	class HotSwap_FreedImages
	{
		// A separate module, so each hot compile replaces its only method and leaves the previous image
		//  with nothing live in it but its string literals
		class TextSource
		{
			public static String GetText()
			{
				/*TextA
				return "hot-literal-A";
				*/
				/*TextB
				return "hot-literal-B";
				*/
				/*TextC
				return "hot-literal-CC";
				*/
				return "base";
			}
		}

		static int InternLength()
		{
			return TextSource.GetText().Intern().Length;
		}

		public static void Test()
		{
			//FreedImages_Start
			int length = InternLength();
		}
	}
}
