#pragma warning disable 168

using System;

namespace IDETest
{
	class DbgCallStackAction
	{
		static int sReturnAddr;

		static void SaveReturnAddr()
		{
			sReturnAddr = (int)Internal.GetReturnAddress(0);
		}

		public static void Test()
		{
			SaveReturnAddr(); //DbgCallStackAction_Call

			int[11] addrs = .(0x1013, 0x10A3, 0x10B3, 0x10C3, 0x10D3, 0x10E3, 0x10F3, 0x1D2C, 0x1EB3, 0x1F2C, 0);
			addrs[10] = sReturnAddr;

			//DbgCallStackAction_Break
			int end = addrs[0];
		}
	}
}
