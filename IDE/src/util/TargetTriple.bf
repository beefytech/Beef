using System;

namespace IDE.Util
{
	class TargetTriple
	{
		public static bool IsTargetTriple(StringView str)
		{
			int dashCount = 0;
			for (let c in str.RawChars)
				if (c == '-')
					dashCount++;
			return dashCount >= 2;
		}

		/// Whether the triple is one the WASI platform can build: WASI 0.1 on wasm32, without threads
		public static bool IsSupportedWasi(StringView str)
		{
			bool isWasm32 = false;
			bool isWasip1 = false;
			for (let elem in str.Split('-'))
			{
				if (elem == "wasm32")
					isWasm32 = true;
				else if ((elem == "wasi") || (elem == "wasip1"))
					isWasip1 = true;
				else if ((elem.StartsWith("wasi")) || (elem == "threads"))
					return false;
			}
			return (isWasm32) && (isWasip1);
		}

		public static Workspace.PlatformType GetPlatformType(StringView str)
		{
			var str;

			// Any WASI version, before "wasm32" makes it Emscripten. Only IsSupportedWasi ones can be built
			for (let elem in str.Split('-'))
			{
				if (elem.StartsWith("wasi"))
					return .Wasi;
			}

			// Remove version from the end
			while (!str.IsEmpty)
			{
				char8 c = str[str.Length - 1];
				if ((c.IsDigit) || (c == '.'))
					str.RemoveFromEnd(1);
				else
					break;
			}

			bool hasLinux = false;
			// "none" may be the vendor (aarch64-none-linux-android) as well as the OS of a
			// bare-metal triple (thumbv7em-none-eabi), so it names the platform only when no other
			// part of the triple does.
			bool hasNone = false;

			for (let elem in str.Split('-'))
			{
				switch (elem)
				{
				case "linux":
					hasLinux = true;
				case "windows":
					return .Windows;
				case "macosx":
					return .macOS;
				case "ios":
					return .iOS;
				case "android",
					 "androideabi":
					return .Android;
				case "wasm32",
					 "wasm64":
					return .Wasm;
				case "none":
					hasNone = true;
				}
			}

			if (hasLinux)
				return .Linux;
			if (hasNone)
				return .None;
			return .Unknown;
		}
	}
}
