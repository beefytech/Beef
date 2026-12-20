using System;

namespace IDETest
{
	static class ComptimeEnum
	{
		public enum Origin
		{
			Internal,
			External
		}

		[Comptime]
		public static void EmitOrigin(Origin value)
		{
			Compiler.MixinRoot(scope $"ComptimeEnum.Origin origin = .{value};");
		}
	}
}
