#pragma warning disable 168

using System;
using System.Diagnostics;
using System.IO;
using System.Threading;

namespace Tests
{
	class FileHandles
	{
#if BF_PLATFORM_LINUX
		// A file the runtime opens is closed in a process it starts, as a Windows handle is not
		// inherited: opened without O_CLOEXEC, every child (a build, a shell) held each file the
		// parent had open.
		[Test]
		public static void TestOpenFilesAreNotInherited()
		{
			String path = "FileHandles_inherit_test.txt";
			FileStream file = scope .();
			Test.Assert(file.Create(path) case .Ok);

			ProcessStartInfo info = scope .();
			info.SetFileName("/bin/sh");
			info.SetArguments("-c \"ls -l /proc/self/fd\"");
			info.UseShellExecute = false;
			info.RedirectStandardOutput = true;
			SpawnedProcess process = scope .();
			Test.Assert(process.Start(info) case .Ok);
			FileStream output = scope .();
			Test.Assert(process.AttachStandardOutput(output) case .Ok);
			String listing = scope .();
			StreamReader reader = scope .(output);
			Test.Assert(reader.ReadToEnd(listing) case .Ok);
			process.WaitFor();

			file.Close();
			File.Delete(path).IgnoreError();
			Test.Assert(listing.Contains("/proc/")); // it listed its descriptors
			Test.Assert(!listing.Contains("FileHandles_inherit_test"));
		}
#endif

		static void CheckText(StringView path, StringView expected)
		{
			String text = scope .();
			Test.Assert(File.ReadAllText(path, text) case .Ok);
			Test.Assert(text == expected);
		}

		[Test]
		public static void TestCopy()
		{
			String fromPath = "FileHandles_copy_from.txt";
			String toPath = "FileHandles_copy_to.txt";
			defer
			{
				File.Delete(fromPath).IgnoreError();
				File.Delete(toPath).IgnoreError();
			}

			// Nothing of a longer destination is left after the copied text
			Test.Assert(File.WriteAllText(fromPath, "one") case .Ok);
			Test.Assert(File.WriteAllText(toPath, "one two three four") case .Ok);
			Test.Assert(File.Copy(fromPath, toPath) case .Ok);
			CheckText(toPath, "one");

			Test.Assert(File.WriteAllText(toPath, "existing") case .Ok);
			Test.Assert(File.Copy(fromPath, toPath, false) case .Err);
			CheckText(toPath, "existing");

			// Whether copying a file onto itself is an error depends on the platform, but it never loses the contents
			File.Copy(fromPath, fromPath).IgnoreError();
			CheckText(fromPath, "one");

			// A directory can't be copied as a file
			Test.Assert(File.Copy(".", toPath) case .Err);
			CheckText(toPath, "existing");
		}

		[Test]
		public static void TestCopyIfNewer()
		{
			String fromPath = "FileHandles_newer_from.txt";
			String toPath = "FileHandles_newer_to.txt";
			String updatedPath = "FileHandles_newer_updated.txt";
			defer
			{
				File.Delete(fromPath).IgnoreError();
				File.Delete(toPath).IgnoreError();
				File.Delete(updatedPath).IgnoreError();
			}
			File.Delete(toPath).IgnoreError();

			Test.Assert(File.WriteAllText(fromPath, "first") case .Ok);
			Test.Assert(File.CopyIfNewer(fromPath, toPath) case .Ok);
			CheckText(toPath, "first");

			// The sleeps are longer than the resolution of file times
			Thread.Sleep(50);
			Test.Assert(File.WriteAllText(toPath, "newer destination") case .Ok);
			Test.Assert(File.CopyIfNewer(fromPath, toPath) case .Ok);
			CheckText(toPath, "newer destination");

			Thread.Sleep(50);
			Test.Assert(File.WriteAllText(fromPath, "second") case .Ok);
			Test.Assert(File.CopyIfNewer(fromPath, toPath) case .Ok);
			CheckText(toPath, "second");

			// The copy keeps the source's time, so a source that is newer than the one we copied still replaces it, even
			//  though it was written before the copy was made
			Thread.Sleep(50);
			Test.Assert(File.WriteAllText(updatedPath, "updated") case .Ok);
			Thread.Sleep(50);
			Test.Assert(File.Copy(fromPath, toPath) case .Ok);
			Test.Assert(File.GetLastWriteTime(toPath).Get() == File.GetLastWriteTime(fromPath).Get());
			Test.Assert(File.CopyIfNewer(updatedPath, toPath) case .Ok);
			CheckText(toPath, "updated");
		}
	}
}
