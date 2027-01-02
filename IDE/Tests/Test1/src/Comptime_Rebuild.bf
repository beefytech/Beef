using System;
using System.Diagnostics;

namespace IDETest.ComptimeRebuild
{
	[AttributeUsage(.Struct, .AlwaysIncludeTarget)]
	struct ComponentAttribute : Attribute, IComptimeTypeApply
	{
		[Comptime]
		public void ApplyToType(Type type)
		{
			Compiler.EmitTypeBody(type, scope $"public static int Value => {Registry.Count()};");
		}
	}

	static class Registry
	{
		[Comptime]
		public static int Count()
		{
			int count = 0;
			for (let decl in Type.TypeDeclarations)
				if (decl.HasCustomAttribute<ComponentAttribute>())
					count++;
			return count;
		}

		public const int Size = Count();
	}

	struct Mask
	{
		public int64[Registry.Size] Bits;
	}

	class Reader
	{
		public static void Test()
		{
			Debug.Assert(sizeof(Mask) == Original.Value * 8);
		}
	}
}
