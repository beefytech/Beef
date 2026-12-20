using System;

namespace IDETest
{
	struct TypeDeclWalkExisting {}

	/*TypeDeclWalk_Start
	[AlwaysInclude]
	struct TypeDeclWalk
	{
		[OnCompile(.TypeInit), Comptime]
		static void Init()
		{
			int count = 0;
			let name = scope String();
			for (let decl in Type.TypeDeclarations)
			{
				name.Clear();
				decl.GetName(name);
				if (name == "TypeDeclWalkExisting")
					count++;
			}
			if (count != 1)
				Runtime.FatalError(scope $"Found {count} declarations of TypeDeclWalkExisting");
		}
	}
	*/
}
