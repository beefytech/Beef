using System;
using System.Collections;
using System.Text;
using System.Threading.Tasks;
using Beefy;
using Beefy.utils;
using System.Diagnostics;
using System.Threading;
using IDE.Util;
using IDE.util;
using System.IO;
using IDE.ui;

namespace IDE
{
	public class WorkspaceFolder
	{
		public String mName ~ delete _;
		public ProjectListViewItem mListViewItem;
		public List<Project> mProjects = new List<Project>() ~ delete _;
		public Self mParent;

		public void GetFullPath(String buffer)
		{
			if (mParent != null)
			{
				mParent.GetFullPath(buffer);
				buffer.Append('/');
			}	
			buffer.Append(mName);
		}

		public static bool IsNameValid(String name)
		{
			if ((name == ".") || (name == ".."))
				return false;

			for (let c in name.DecodedChars)
			{
				switch (c)
				{
				case '/', '\\',  '<',  '>', '"', '\'', ':', '&', '*', '#', '|', '?':
					return false;
				}	
			}
			return true;
		}
	}

	[Reflect(.StaticFields | .NonStaticFields | .ApplyToInnerTypes)]
    public class Workspace
    {
		public class ProjectFileEntry
		{
			public String mPath = new .() ~ delete _;
			public DateTime mLastWriteTime;
			public String mProjectName ~ delete _;

			public this(StringView path, StringView projectName = null)
			{
				mPath.Set(path);
				if (projectName != default)
					mProjectName = new .(projectName);
				UpdateLastWriteTime();
			}

			public bool HasFileChanged()
			{
				if (mLastWriteTime == default)
					return false;
				if (File.GetLastWriteTime(mPath) case .Ok(var dt))
				{
					if (dt != mLastWriteTime)
					{
						mLastWriteTime = dt;
						return true;
					}
				}
				return false;
			}

			public void UpdateLastWriteTime()
			{
				if (File.GetLastWriteTime(mPath) case .Ok(var dt))
					mLastWriteTime = dt;
			}
		}

        public enum IntermediateType
        {
            Object,
            IRCode,
            ObjectAndIRCode,
			Bitcode,
			BitcodeAndIRCode,
        }

		public enum ReflectKind
		{
			Normal,
			Minimal
		}

		public enum PlatformType
		{
			case Unknown;
			case Windows;
			case Linux;
			case macOS;
			case iOS;
			case Android;
			case Wasm; // Emscripten
			case None; //Bare-metal
			case Wasi; // WASI 0.1 (preview1)

#if BF_PLATFORM_WINDOWS
			public bool IsWSL => this == .Linux;
#else
			public bool IsWSL => false;
#endif

			// WinDebugger hot swaps natively, and on Linux the LLDB backend does. This gives the saved
			//  AllowHotSwapping default, so it mustn't depend on the host: a value equal to the default
			//  isn't saved, so a host-dependent default would drop an explicit setting from a workspace
			//  file shared between hosts. Options.IsHotSwappingEnabled is what applies the host
			public bool SupportsHotSwapping => (this == .Windows) || (this == .Linux);
			
			public static PlatformType GetFromName(StringView name, StringView targetTriple = default)
			{
				if (!targetTriple.IsWhiteSpace)
					return TargetTriple.GetPlatformType(targetTriple);

				if ((name.Equals("Win32", true)) || (name.Equals("Win64", true)))
					return .Windows;
				if ((name.Equals("Linux32", true)) || (name.Equals("Linux64", true)))
					return .Linux;
				if (name.Equals("macOS", true))
					return .macOS;
				if (name.Equals("iOS", true))
					return .iOS;
				if ((name.Equals("wasm32", true)) || (name.Equals("wasm64", true)))
					return .Wasm;
				if (name.Equals("wasip1", true))
					return .Wasi;
				if (name.Equals("none", true))
					return .None;
				return TargetTriple.GetPlatformType(name);
			}

			public static PlatformType GetHostPlatform()
			{
#if BF_PLATFORM_WINDOWS
				return .Windows;
#endif

#if BF_PLATFORM_LINUX
				return .Linux;
#endif

#if BF_PLATFORM_MACOS
				return .macOS;
#endif

#unwarn
				return .Unknown;
			}

			public static int GetPtrSizeByName(String name)
			{
				if ((name.EndsWith("32")) && (!TargetTriple.IsTargetTriple(name)))
					return 4;
				if (name.StartsWith("armv", .OrdinalIgnoreCase))
					return 4;
				if (name.StartsWith("i686-", .OrdinalIgnoreCase))
					return 4;
				if (name.Equals("wasip1", .OrdinalIgnoreCase))
					return 4;
				if ((name.StartsWith("wasm32-", .OrdinalIgnoreCase)) && (TargetTriple.GetPlatformType(name) == .Wasi))
					return 4;
				return 8;
			}

			public static bool GetTargetTripleByName(String name, ToolsetType toolsetType, String outTriple)
			{
				if (name.Equals("Win32", .OrdinalIgnoreCase))
					outTriple.Append((toolsetType == .GNU) ? "i686-pc-windows-gnu" : "i686-pc-windows-msvc");
				else if (name.Equals("Win64", .OrdinalIgnoreCase))
					outTriple.Append((toolsetType == .GNU) ? "x86_64-pc-windows-gnu" : "x86_64-pc-windows-msvc");
				else if (name.Equals("Linux32", .OrdinalIgnoreCase))
					outTriple.Append("i686-unknown-linux-gnu");
				else if (name.Equals("Linux64", .OrdinalIgnoreCase))
				{
					if (IDEApp.sArch64Name == "aarch64")
						outTriple.Append("aarch64-unknown-linux-gnu");
					else
						outTriple.Append("x86_64-unknown-linux-gnu");
				}
				else if (name.Equals("macOS", .OrdinalIgnoreCase))
				{
					if (IDEApp.sArch64Name == "aarch64")
						outTriple.Append("aarch64-apple-macosx11.0.0");
					else
						outTriple.Append("x86_64-apple-macosx10.8.0");
				}
				else if (name.Equals("iOS", .OrdinalIgnoreCase))
					outTriple.Append("arm64-apple-ios");
				else if (name.Equals("wasm32", .OrdinalIgnoreCase))
					outTriple.Append("wasm32-unknown-emscripten");
				else if (name.Equals("wasm64", .OrdinalIgnoreCase))
					outTriple.Append("wasm64-unknown-emscripten");
				else if (name.Equals("wasip1", .OrdinalIgnoreCase))
					outTriple.Append("wasm32-unknown-wasip1");
				else if ((name.StartsWith("wasm32-wasi", .OrdinalIgnoreCase)) && (!TargetTriple.IsTargetTriple(name)))
				{
					// "wasm32-wasip1" and the like: the compiler takes its pointer size from the triple, so it has to have one
					//  even for a WASI version that can't be built
					outTriple.Append("wasm32-unknown-", name.Substring("wasm32-".Length));
				}
				else
					return false;
				return true;
			}
		}

		public enum ToolsetType
		{
			case GNU;
			case Microsoft;
			case LLVM;

			public static ToolsetType GetDefaultFor(PlatformType platformType, bool isRelease)
			{
				if (((platformType == .Windows) || (platformType == .Linux)) && (isRelease))
					return .LLVM;
				if (platformType == .Windows)
					return .Microsoft;
				
				return .GNU;
			}
		}

		public enum BuildKind
		{
			case Normal;
			case Test;
		}

        public enum COptimizationLevel
        {
            O0,
            O1,
            O2,
            O3,
            Ofast,
            Og,            
        }

		public enum ProjectLoadState
		{
			None,
			Loaded,
			ReadyToLoad,
			Preparing,
			Failed
		}

        public class ConfigSelection : IHashable, IEquatable
        {
            public bool mEnabled = true;
            public String mConfig ~ delete _;
            public String mPlatform ~ delete _;

            public ConfigSelection Duplicate()
            {
                ConfigSelection cs = new ConfigSelection();
                cs.mEnabled = mEnabled;
                cs.mConfig = new String(mConfig);
                cs.mPlatform = new String(mPlatform);
                return cs;
            }

            public bool Equals(Object value)
            {
                ConfigSelection other = value as ConfigSelection;
                if (other == null)
                    return false;
                return (mEnabled == other.mEnabled) &&
                    (mConfig == other.mConfig) &&
                    (mPlatform == other.mPlatform);                  
            }

            public int GetHashCode()
            {
                return mConfig.GetHashCode();
            }
        }

		public enum AllocType
		{
			CRT,
			Debug,
			Stomp,
			JEMalloc,
			JEMalloc_Debug,
			TCMalloc,
			TCMalloc_Debug,
			Custom
		}

		public enum RuntimeKind
		{
			Default,
			Reduced,
			Disabled
		}

		public class BeefGlobalOptions
		{
			[Reflect]
			public List<String> mPreprocessorMacros = new List<String>() ~ DeleteContainerAndItems!(_);
			/*[Reflect]
			public String mTargetTriple = new .() ~ delete _;*/
			[Reflect]
			public List<DistinctBuildOptions> mDistinctBuildOptions = new List<DistinctBuildOptions>() ~ DeleteContainerAndItems!(_);
		}

        public class Options
        {
			[Reflect]
			public ToolsetType mToolsetType;
			[Reflect]
			public BuildKind mBuildKind;

			[Reflect]
			public bool mIncrementalBuild = true;
			[Reflect]
			public IntermediateType mIntermediateType;
			[Reflect]
			public String mTargetTriple = new String() ~ delete _;
			[Reflect]
			public String mTargetCPU = new String() ~ delete _;
			[Reflect]
			public BuildOptions.SIMDSetting mBfSIMDSetting = .SSE2;
			[Reflect]
			public BuildOptions.BfOptimizationLevel mBfOptimizationLevel;
			[Reflect]
			public BuildOptions.FloatingPointMode mBfFloatingPointMode = .Precise;
			[Reflect]
			public BuildOptions.FMASetting mBfFMASetting = .TargetDefault;
			[Reflect]
			public BuildOptions.SIMDSetting mCSIMDSetting = .SSE2;
			[Reflect]
			public COptimizationLevel mCOptimizationLevel;
			[Reflect]
			public BuildOptions.LTOType mLTOType;
			[Reflect]
			public bool mNoOmitFramePointers;
			[Reflect]
			public bool mLargeStrings;
			[Reflect]
			public bool mLargeCollections;
			[Reflect]
			public RuntimeKind mRuntimeKind;
			[Reflect]
			public ReflectKind mReflectKind;
			[Reflect]
			public AllocType mAllocType = .CRT;
			[Reflect]
			public String mAllocMalloc = new String() ~ delete _;
			[Reflect]
			public String mAllocFree = new String() ~ delete _;

			[Reflect]
            public BuildOptions.EmitDebugInfo mEmitDebugInfo;
			[Reflect]
            public bool mInitLocalVariables;
            //public bool mAllowStructByVal;
			[Reflect]
            public bool mRuntimeChecks;
			[Reflect]
            public bool mEmitDynamicCastCheck;
			[Reflect]
            public bool mEnableObjectDebugFlags;
			[Reflect]
            public bool mEmitObjectAccessCheck; // Only valid with mObjectHasDebugFlags
			[Reflect]
			public bool mArithmeticCheck;
			[Reflect]
            public bool mEnableRealtimeLeakCheck;
			[Reflect]
            public bool mEnableSideStack;
			[Reflect]
			public bool mAllowHotSwapping;
			[Reflect]
			public int32 mAllocStackTraceDepth;
			[Reflect]
			public List<String> mPreprocessorMacros = new List<String>() ~ DeleteContainerAndItems!(_);
			[Reflect]
			public List<DistinctBuildOptions> mDistinctBuildOptions = new List<DistinctBuildOptions>() ~ DeleteContainerAndItems!(_);

            public Dictionary<String, ConfigSelection> mConfigSelections = new Dictionary<String, ConfigSelection>() ~ DeleteDictionaryAndKeysAndValues!(_);

			public ~this()
			{
			}

			public bool LeakCheckingEnabled
			{
				get
				{
#if BF_PLATFORM_WINDOWS
					return mEnableRealtimeLeakCheck && mEnableObjectDebugFlags && (mAllocType == .Debug) && (mRuntimeKind != .Disabled);
#else
					return false;
#endif
				}
			}
			
			// Whether to hot swap from this host. Hot swapping a Linux platform needs the LLDB backend,
			//  which only a Linux host has: from a Windows host a Linux platform is WSL, which launches
			//  through '@gdb_wsl'. mAllowHotSwapping itself stays as saved (see PlatformType.SupportsHotSwapping)
			public bool IsHotSwappingEnabled(PlatformType platformType)
			{
				if ((platformType == .Linux) && (PlatformType.GetHostPlatform() != .Linux))
					return false;
				return mAllowHotSwapping;
			}

			public void CopyFrom(Workspace.Options prev)
			{
				mToolsetType = prev.mToolsetType;
				mBuildKind = prev.mBuildKind;

				mIncrementalBuild = prev.mIncrementalBuild;
				mIntermediateType = prev.mIntermediateType;
				mTargetTriple.Set(prev.mTargetTriple);
				mTargetCPU.Set(prev.mTargetCPU);
				mBfSIMDSetting = prev.mBfSIMDSetting;
				mBfOptimizationLevel = prev.mBfOptimizationLevel;
				mBfFloatingPointMode = prev.mBfFloatingPointMode;
				mBfFMASetting = prev.mBfFMASetting;
				mCSIMDSetting = prev.mCSIMDSetting;
				mCOptimizationLevel = prev.mCOptimizationLevel;
				mLTOType = prev.mLTOType;
				mNoOmitFramePointers = prev.mNoOmitFramePointers;
				mLargeStrings = prev.mLargeStrings;
				mLargeCollections = prev.mLargeCollections;
				mRuntimeKind = prev.mRuntimeKind;
				mReflectKind = prev.mReflectKind;
				mAllocType = prev.mAllocType;
				mAllocMalloc.Set(prev.mAllocMalloc);
				mAllocFree.Set(prev.mAllocFree);

				mEmitDebugInfo = prev.mEmitDebugInfo;
				mInitLocalVariables = prev.mInitLocalVariables;
				mRuntimeChecks = prev.mRuntimeChecks;
				mEmitDynamicCastCheck = prev.mEmitDynamicCastCheck;
				mEnableObjectDebugFlags = prev.mEnableObjectDebugFlags;
				mEmitObjectAccessCheck = prev.mEmitObjectAccessCheck;
				mArithmeticCheck = prev.mArithmeticCheck;
				mEnableRealtimeLeakCheck = prev.mEnableRealtimeLeakCheck;
				mEnableSideStack = prev.mEnableSideStack;
				mAllowHotSwapping = prev.mAllowHotSwapping;
				mAllocStackTraceDepth = prev.mAllocStackTraceDepth;

				for (var preProc in prev.mPreprocessorMacros)
					mPreprocessorMacros.Add(new String(preProc));

				for (var typeOptionKV in prev.mConfigSelections)
				{
					let prevConfig = typeOptionKV.value;
					let newConfig = prevConfig.Duplicate();
					mConfigSelections[new .(typeOptionKV.key)] = newConfig;
				}

				for (var typeOption in prev.mDistinctBuildOptions)
				{
					var newTypeOption = typeOption.Duplicate();
					mDistinctBuildOptions.Add(newTypeOption);
				}
			}
        }

        public class Config
        {
            public Dictionary<String, Options> mPlatforms = new Dictionary<String, Options>() ~ DeleteDictionaryAndKeysAndValues!(_);
        }

		public BeefGlobalOptions mBeefGlobalOptions = new BeefGlobalOptions() ~ delete _;
        public Dictionary<String, Config> mConfigs = new Dictionary<String, Config>() ~ DeleteDictionaryAndKeysAndValues!(_);
		public HashSet<String> mExtraPlatforms = new .() ~ DeleteContainerAndItems!(_);

        public class ProjectSourceCompileInstance
        {
            public String mSource ~ delete _;
			public SourceHash mSourceHash;
            public IdSpan mSourceCharIdData ~ _.Dispose();
			public int32 mRefCount = 1;

			public this()
			{
			}

			public void Deref()
			{
				if (--mRefCount == 0)
					delete this;
			}

			public ~this()
			{
			}
        }

        public class CompileInstance
        {
			public enum CompileResult
			{
				Compiling,
				Success,
				PendingHotLoad,
				Failure,
			}

            public Dictionary<ProjectItem, ProjectSourceCompileInstance> mProjectItemCompileInstances = new Dictionary<ProjectItem, ProjectSourceCompileInstance>() ~ delete _;
            public CompileResult mCompileResult = .Compiling;
			public bool mIsReused;

			public ~this()
			{
				for (var compileInstance in mProjectItemCompileInstances.Values)
					if (compileInstance != null)
						compileInstance.Deref();
			}
        }

		public class ProjectSpec
		{
			public String mProjectName ~ delete _;
			public VerSpec mVerSpec ~ _.Dispose();
		}

		public enum Lock
		{
			case Cache;
			case Local(String path);
			case Git(String url, String tag, String hash);

			public void Dispose()
			{
				switch (this)
				{
				case .Cache:
				case .Local(let path):
					delete path;
				case Git(var url, var tag, var hash):
					delete url;
					delete tag;
					delete hash;
				}
			}
		}

		public Monitor mMonitor = new Monitor() ~ delete _;
        public String mName ~ delete _;
        public String mDir ~ delete _;
		public CompositeFile mCompositeFile ~ delete _;
		public List<WorkspaceFolder> mWorkspaceFolders = new List<WorkspaceFolder>() ~ DeleteContainerAndItems!(_);
        public List<Project> mProjects = new List<Project>() ~ DeleteContainerAndItems!(_);
		public List<ProjectSpec> mProjectSpecs = new .() ~ DeleteContainerAndItems!(_);
		public List<ProjectFileEntry> mProjectFileEntries = new .() ~ DeleteContainerAndItems!(_);
		public Dictionary<String, Project> mProjectNameMap = new .() ~ DeleteDictionaryAndKeys!(_);
		public Dictionary<String, Lock> mProjectLockMap = new .() ~
			{
				for (var kv in ref _)
				{
					delete kv.key;
					kv.valueRef.Dispose();
				}
				delete _;
			}
        public Project mStartupProject;
		public bool mLoading;
		public bool mNeedsCreate;
        public bool mHasChanged;
		public bool mHadHotCompileSinceLastFullCompile;
		public bool mForceNextCompile;
        public List<CompileInstance> mCompileInstanceList = new List<CompileInstance>() ~ DeleteContainerAndItems!(_); // First item is primary compile, secondaries are hot reloads
		public List<String> mPlatforms = new List<String>() ~ DeleteContainerAndItems!(_);
		public bool mIsDebugSession;
		public ProjectLoadState mProjectLoadState;

		public int32 HotCompileIdx
		{
			get
			{
				return (.)mCompileInstanceList.Count - 1;
			}
		}

		public bool IsSingleFileWorkspace
		{
			get
			{
				return mCompositeFile != null;
			}
		}

		public bool IsDebugSession
		{
			get
			{
				return mIsDebugSession;
			}
		}

        public this()
        {
			
        }

		public bool IsInitialized
		{
			get
			{
				return (mName != null) || (IsDebugSession);
			}
		}

        public void SetChanged()
        {
            mHasChanged = true;
        }

		public void MarkPlatformNamesDirty()
		{
			ClearAndDeleteItems(mPlatforms);
		}

		public virtual void GetBeefExtensions(List<String> extList)
		{

		}

		public virtual bool CheckExtension(StringView extName)
		{
			return false;
		}

		public void SetLock(StringView projectName, Lock lock)
		{
			if (mProjectLockMap.TryAddAlt(projectName, var keyPtr, var valuePtr))
			{
				*keyPtr = new .(projectName);
				*valuePtr = lock;
			}
			else
			{
				valuePtr.Dispose();
				*valuePtr = lock;
			}
		}

		public void GetPlatformList(List<String> outList)
		{
			if (mPlatforms.IsEmpty)
			{
				HashSet<String> platformSet = scope .();

				void Add(String str)
				{
					if (platformSet.Add(str))
						mPlatforms.Add(new String(str));
				}

				Add(IDEApp.sPlatform32Name);
				Add(IDEApp.sPlatform64Name);

				for (let config in mConfigs.Values)
				{
					for (let platform in config.mPlatforms.Keys)
						Add(platform);
				}

				/*for (let project in mProjects)
				{
					for (let config in project.mConfigs.Values)
					{
						for (let platform in config.mPlatforms.Keys)
							Add(platform);
					}
				}*/

				for (let extraPlatform in mExtraPlatforms)
					Add(extraPlatform);

				mPlatforms.Sort(scope (a, b) => String.Compare(a, b, true));
			}

			for (let str in mPlatforms)
				outList.Add(str);
		}


        public Options GetOptions(String configName, String platformName)
        {
            Config config;
            mConfigs.TryGetValue(configName, out config);
            if (config == null)
                return null;
            Options options;
            config.mPlatforms.TryGetValue(platformName, out options);
            return options;
        }

		public void GetWorkspaceRelativePath(StringView inAbsPath, String outRelPath)
		{
			if ((inAbsPath.Length > mDir.Length) &&
				(Path.Equals(.(inAbsPath, 0, mDir.Length), mDir)) &&
				(Path.IsDirectorySeparatorChar(inAbsPath[mDir.Length])))
			{
				outRelPath.Append(StringView(inAbsPath, mDir.Length + 1));
			}
			else
				outRelPath.Append(inAbsPath);
		}

		public void GetWorkspaceAbsPath(StringView inRelPath, String outAbsPath)
		{
			if (inRelPath.IsEmpty)
				return;

			if (inRelPath.StartsWith('$'))
			{
				outAbsPath.Append(inRelPath);
				return;
			}

			Path.GetAbsolutePath(inRelPath, mDir, outAbsPath);
		}

        public virtual void Serialize(StructuredData data)
        {
			void WriteStrings(String name, List<String> strs)
			{
				if (!strs.IsEmpty)
				{
				    using (data.CreateArray(name))
				    {
				        for (var str in strs)
				            data.Add(str);
				    }
				}
			}

			void WriteDistinctOptions(List<DistinctBuildOptions> distinctBuildOptions)
			{
				if (distinctBuildOptions.IsEmpty)
					return;
				using (data.CreateArray("DistinctOptions"))
				{
					for (let typeOptions in distinctBuildOptions)
					{
						// This '.Deleted' can only happen if we're editing the properties but haven't committed yet
						if (typeOptions.mCreateState == .Deleted)
							continue;
						using (data.CreateObject())
							typeOptions.Serialize(data);
					}
					data.RemoveIfEmpty();
				}
			}

			if (!IsSingleFileWorkspace)
				data.Add("FileVersion", 1);

			var extList = GetBeefExtensions(.. scope .());
			defer extList.ClearAndDeleteItems();
			if (!extList.IsEmpty)
			{
				WriteStrings("Extensions", extList);
			}
			
			using (data.CreateObject("Workspace"))
			{
				if (mStartupProject != null)
					data.Add("StartupProject", mStartupProject.mProjectName);
				WriteStrings("PreprocessorMacros", mBeefGlobalOptions.mPreprocessorMacros);
				//data.ConditionalAdd("TargetTriple", mBeefGlobalOptions.mTargetTriple, "");
				WriteDistinctOptions(mBeefGlobalOptions.mDistinctBuildOptions);
				data.RemoveIfEmpty();
			}

			if (!mProjectSpecs.IsEmpty)
			{
				using (data.CreateObject("Projects"))
				{
					for (var projSpec in mProjectSpecs)
					{
						projSpec.mVerSpec.Serialize(projSpec.mProjectName, data);
					}
				}
			}

			//
			{
				List<Project> unlockedProject = scope .();
				List<Project> lockedProject = scope .();
				for (var project in mProjects)
				{
					if (project.mLocked != project.mLockedDefault)
					{
						if (project.mLocked)
							lockedProject.Add(project);
						else
							unlockedProject.Add(project);
					}
				}

				if (!lockedProject.IsEmpty)
				{
					using (data.CreateArray("Locked"))
					{
						for (let project in lockedProject)
							data.Add(project.mProjectName);
					}
				}

				if (!unlockedProject.IsEmpty)
				{
					using (data.CreateArray("Unlocked"))
					{
						for (let project in unlockedProject)
							data.Add(project.mProjectName);
					}
				}
			}

			if (!mWorkspaceFolders.IsEmpty)
			{
			    using (data.CreateObject("WorkspaceFolders"))
			    {
					String fullPathBuffer = scope .();
			        for (let folder in mWorkspaceFolders)
			        {
						fullPathBuffer.Clear();
			            folder.GetFullPath(fullPathBuffer);
			            using (data.CreateArray(fullPathBuffer, true))
			            {
							if (folder.mProjects != null)
							{
								for (let project in folder.mProjects)
								{
								    data.Add(project.mProjectName);
								}
							}
			            }
			        }
			    }
			}

			HashSet<String> seenPlatforms = scope .();
			HashSet<String> writtenPlatforms = scope .();
			writtenPlatforms.Add(IDEApp.sPlatform32Name);
			writtenPlatforms.Add(IDEApp.sPlatform64Name);
			for (let platformName in mExtraPlatforms)
				seenPlatforms.Add(platformName);

			HashSet<String> seenConfigs = scope .();
			HashSet<String> writtenConfigs = scope .();
			writtenConfigs.Add("Debug");
			writtenConfigs.Add("Release");
			writtenConfigs.Add("Paranoid");
			writtenConfigs.Add("Test");

            using (data.CreateObject("Configs"))
            {
                for (var configKeyValue in mConfigs)
                {
					var configName = configKeyValue.key;
					//bool isRelease = configName.Contains("Release");
#unwarn
					bool isDebug = configName.Contains("Debug");
					bool isRelease = configName.Contains("Release");
					bool isParanoid = configName.Contains("Paranoid");
					bool isTest = configName.Contains("Test");

                    var config = configKeyValue.value;
                    using (data.CreateObject(configName))
                    {
                        for (var platformKeyValue in config.mPlatforms)
                        {
                            var options = platformKeyValue.value;
							var platformName = platformKeyValue.key;

							let platformType = PlatformType.GetFromName(platformName);

                            using (data.CreateObject(platformName))
                            {
								using (data.CreateArray("PreprocessorMacros"))
								{
								    for (var macro in options.mPreprocessorMacros)
								        data.Add(macro);
									data.RemoveIfEmpty();
								}

								data.ConditionalAdd("Toolset", options.mToolsetType, ToolsetType.GetDefaultFor(platformType, isRelease));
								data.ConditionalAdd("BuildKind", options.mBuildKind, isTest ? .Test : .Normal);
								data.ConditionalAdd("TargetTriple", options.mTargetTriple);
								data.ConditionalAdd("TargetCPU", options.mTargetCPU);
                                data.ConditionalAdd("BfSIMDSetting", options.mBfSIMDSetting, .SSE2);
								data.ConditionalAdd("BfFloatingPointMode", options.mBfFloatingPointMode, .Precise);
								data.ConditionalAdd("BfFMASetting", options.mBfFMASetting, .TargetDefault);
								if (platformType == .Windows)
                                	data.ConditionalAdd("BfOptimizationLevel", options.mBfOptimizationLevel, isRelease ? .O2 : (platformName == "Win64") ? .OgPlus : .O0);
								else
									data.ConditionalAdd("BfOptimizationLevel", options.mBfOptimizationLevel, isRelease ? .O2 : .O0);
								data.ConditionalAdd("LTOType", options.mLTOType, BuildOptions.LTOType.GetDefaultFor(platformType, isRelease));
								data.ConditionalAdd("AllocType", options.mAllocType, ((isRelease) || (platformType == .Wasi)) ? .CRT : .Debug);
								data.ConditionalAdd("AllocMalloc", options.mAllocMalloc, "");
								data.ConditionalAdd("AllocFree", options.mAllocFree, "");

                                data.ConditionalAdd("EmitDebugInfo", options.mEmitDebugInfo, .Yes);
                                data.ConditionalAdd("NoOmitFramePointers", options.mNoOmitFramePointers, false);
								data.ConditionalAdd("LargeStrings", options.mLargeStrings, false);
								data.ConditionalAdd("LargeCollections", options.mLargeCollections, false);
								data.ConditionalAdd("RuntimeKind", options.mRuntimeKind);
								data.ConditionalAdd("ReflectKind", options.mReflectKind);
                                data.ConditionalAdd("InitLocalVariables", options.mInitLocalVariables, false);
                                data.ConditionalAdd("RuntimeChecks", options.mRuntimeChecks, !isRelease);
                                data.ConditionalAdd("EmitDynamicCastCheck", options.mEmitDynamicCastCheck, !isRelease);
                                data.ConditionalAdd("EnableObjectDebugFlags", options.mEnableObjectDebugFlags, (!isRelease) && (platformType != .Wasi));
                                data.ConditionalAdd("EmitObjectAccessCheck", options.mEmitObjectAccessCheck, (!isRelease) && (platformType != .Wasi));
								data.ConditionalAdd("ArithmeticCheck", options.mArithmeticCheck, false);
                                data.ConditionalAdd("EnableRealtimeLeakCheck", options.mEnableRealtimeLeakCheck, (platformType == .Windows) && !isRelease);
                                data.ConditionalAdd("EnableSideStack", options.mEnableSideStack, (platformType == .Windows) && isParanoid);
								data.ConditionalAdd("AllowHotSwapping", options.mAllowHotSwapping, (platformType.SupportsHotSwapping) && (!isRelease));
								data.ConditionalAdd("AllocStackTraceDepth", options.mAllocStackTraceDepth, 1);

								data.ConditionalAdd("IncrementalBuild", options.mIncrementalBuild, !isRelease);
                                data.ConditionalAdd("IntermediateType", options.mIntermediateType, .Object);

                                data.ConditionalAdd("CSIMDSetting", options.mCSIMDSetting, .SSE2);
                                data.ConditionalAdd("COptimizationLevel", options.mCOptimizationLevel, isRelease ? .O2 : .O0);

                                using (data.CreateObject("ConfigSelections", true))
                                {
                                    for (var configPair in options.mConfigSelections)
                                    {
										let projectName = configPair.key;
                                        
										var configSelection = configPair.value;
										bool wantEntry = configSelection.mEnabled != true;
										wantEntry |= configSelection.mPlatform != platformName;

										String expectConfig = configName;
										if (isTest)
										{
											if (projectName != mProjects[0].mProjectName)
												expectConfig = "Debug";

											if (!wantEntry)
											{
												// If we are leaving this entry blank and we have the 'Test' type set for an explicitly-test project
												// then just skip the whole entry
												var project = FindProject(projectName);
												if ((project != null) && (project.mGeneralOptions.mTargetType == .BeefTest) && (configName == "Test"))
													continue;
											}
										}
										wantEntry |= configSelection.mConfig != expectConfig;

										if (!wantEntry)
											continue;

										using (data.CreateObject(projectName))
										{
                                            data.ConditionalAdd("Enabled", configSelection.mEnabled, true);
                                            data.ConditionalAdd("Config", configSelection.mConfig, expectConfig);
                                            data.ConditionalAdd("Platform", configSelection.mPlatform, platformName);
											data.RemoveIfEmpty();
                                        }
                                    }
									data.RemoveIfEmpty();
                                }

								WriteDistinctOptions(options.mDistinctBuildOptions);

								if (!data.IsEmpty)
									writtenPlatforms.Add(platformName);
								seenPlatforms.Add(platformName);
                            }
                        }

						
						if (!data.IsEmpty)
							writtenConfigs.Add(configName);
						seenConfigs.Add(configName);
                    }
                }
            }

			void WriteExtra(String name, HashSet<String> seenSet, HashSet<String> writtenSet)
			{
				List<String> extraList = scope .();
				for (let platformName in seenSet)
				{
					if (!writtenSet.Contains(platformName))
					{
						extraList.Add(platformName);
					}
				}
				if (!extraList.IsEmpty)
				{
					extraList.Sort();
					using (data.CreateArray(name))
					{
						for (let platformName in extraList)
							data.Add(platformName);
					}
				}
			}

			WriteExtra("ExtraConfigs", seenConfigs, writtenConfigs);
			WriteExtra("ExtraPlatforms", seenPlatforms, writtenPlatforms);
        }

		public void ClearProjectNameCache()
		{
			using (mMonitor.Enter())
			{
				for (var key in mProjectNameMap.Keys)
					delete key;
				mProjectNameMap.Clear();
			}
		}

		public void AddProjectToCache(Project project)
		{
			using (mMonitor.Enter())
			{
				int GetNamePriority(StringView name, Project project)
				{
					if (project.mProjectName == name)
						return 2;
					if (project.mProjectNameDecl == name)
						return 1;
					return 0;
				}

				void Add(String name, Project project)
				{
					String nameUpper = scope .(name)..ToUpper();
					if (mProjectNameMap.TryAdd(nameUpper, var keyPtr, var valuePtr))
					{
						*keyPtr = new String(nameUpper);
						*valuePtr = project;
					}
					else
					{
						if (GetNamePriority(name, project) > GetNamePriority(*keyPtr, *valuePtr))
							*valuePtr = project;
					}
				}
	
				Add(project.mProjectName, project);

				if (project.mProjectNameDecl !== project.mProjectName)
					Add(project.mProjectNameDecl, project);
	
				for (var alias in project.mGeneralOptions.mAliases)
					Add(alias, project);
			}
		}

        public Project FindProject(StringView projectName)
        {
			using (mMonitor.Enter())
			{
				if (mProjectNameMap.IsEmpty)
				{
					void Add(String name, Project project)
					{
						String nameUpper = scope .(name)..ToUpper();
						bool added = mProjectNameMap.TryAdd(nameUpper, var keyPtr, var valuePtr);
						if (!added)
							return;
						*keyPtr = new String(nameUpper);
						*valuePtr = project;
					}

					for (var project in mProjects)
					{
						Add(project.mProjectName, project);
						if (project.mProjectName != project.mProjectNameDecl)
							Add(project.mProjectNameDecl, project);
					}
					
					for (var project in mProjects)
					{
						for (var alias in project.mGeneralOptions.mAliases)
							Add(alias, project);
					}
				}

				String projectNameUpper = scope .(projectName)..ToUpper();
	            if (mProjectNameMap.TryGet(projectNameUpper, var matchKey, var value))
				{
					return value;
				}
			}
			return null;
        }

		public void SetupDefault(Options options, String configName, String platformName)
		{
#unwarn
			//bool isDebug = configName.Contains("Debug");
#unwarn
			bool isRelease = configName.Contains("Release");
#unwarn
			bool isParanoid = configName.Contains("Paranoid");
			bool isTest = configName.Contains("Test");
			let platformType = PlatformType.GetFromName(platformName);

			/*if (TargetTriple.IsTargetTriple(platformName))
			{
				options.mToolsetType = .None;
			}*/

			options.mBfOptimizationLevel = isRelease ? .O2 : .O0;
			options.mBfSIMDSetting = .SSE2;
			options.mBfFloatingPointMode = .Precise;
			options.mBfFMASetting = .TargetDefault;
			if (platformType == .Windows)
				options.mBfOptimizationLevel = isRelease ? .O2 : (platformName == "Win64") ? .OgPlus : .O0;
			
			options.mLTOType = BuildOptions.LTOType.GetDefaultFor(platformType, isRelease);
			options.mToolsetType = ToolsetType.GetDefaultFor(platformType, isRelease);

			options.mAllocType = isRelease ? .CRT : .Debug;
			options.mEmitDebugInfo = .Yes;
			options.mNoOmitFramePointers = false;
			options.mLargeStrings = false;
			options.mLargeCollections = false;
			options.mRuntimeKind = .Default;
			options.mReflectKind = .Normal;
			options.mInitLocalVariables = false;
			options.mRuntimeChecks = !isRelease;
			options.mEmitDynamicCastCheck = !isRelease;
			options.mEnableObjectDebugFlags = !isRelease;
			options.mEmitObjectAccessCheck = !isRelease;
			options.mArithmeticCheck = false;

			if (platformType == .Windows)
			{
				options.mEnableRealtimeLeakCheck = !isRelease;
				options.mEnableSideStack = isParanoid;
			}
			else
			{
	            options.mEnableRealtimeLeakCheck = false;
	            options.mEnableSideStack = false;
			}
			options.mAllowHotSwapping = ((platformType.SupportsHotSwapping) && (!isRelease));

			if ((platformType == .Wasm) || (platformType == .Wasi))
			{
				options.mAllocType = .CRT;
				options.mEnableObjectDebugFlags = false;
				options.mEmitObjectAccessCheck = false;
			}

			options.mIncrementalBuild = !isRelease;

            options.mAllocStackTraceDepth = 1;
			options.mIntermediateType = (platformType == .iOS) ? .Bitcode : .Object;
			options.mCSIMDSetting = .SSE2;
			options.mCOptimizationLevel = isRelease ? .O2 : .O0;

			options.mBuildKind = isTest ? .Test : .Normal;

			//TODO:
			//options.mIntermediateType = .ObjectAndIRCode;
		}

        public virtual void Deserialize(StructuredData data)
        {
			DeleteDictionaryAndKeysAndValues!(mConfigs);
			mConfigs = new Dictionary<String, Config>();

			if (data.Contains("Extensions"))
			{
				for (data.Enumerate("Extensions"))
				{
					var extName = data.GetCurString(.. scope .());
					if (!CheckExtension(extName))
					{
						gApp.Fail(scope $"This workspace requires extension '{extName}'");
					}
				}
			}

			using (data.Open("Workspace"))
			{
				for (data.Enumerate("PreprocessorMacros"))
				{
					var str = new String();
					data.GetCurString(str);
				    mBeefGlobalOptions.mPreprocessorMacros.Add(str);
				}
				//data.GetString("TargetTriple", mBeefGlobalOptions.mTargetTriple);

				for (data.Enumerate("DistinctOptions"))
				{
					var typeOptions = new DistinctBuildOptions();
					typeOptions.Deserialize(data);
					mBeefGlobalOptions.mDistinctBuildOptions.Add(typeOptions);
				}
			}

            for (var configNameKey in data.Enumerate("Configs"))
            {
                Config config = new Config();
				//let configName = new String(data.Keys[configIdx]);
				let configName = new String(configNameKey);
				bool isRelease = configName.Contains("Release");
				bool isParanoid = configName.Contains("Paranoid");
				bool isTest = configName.Contains("Test");
				//bool isDebug = configName.Contains("Debug");
                mConfigs[configName] = config;
                
				for (var platformNameKey in data.Enumerate())
                {
                    Options options = new Options();
					let platformName = new String(platformNameKey);
					let platformType = PlatformType.GetFromName(platformName);
                    config.mPlatforms[platformName] = options;
                    
					SetupDefault(options, configName, platformName);

					for (data.Enumerate("PreprocessorMacros"))
					{
						var str = new String();
						data.GetCurString(str);
				        options.mPreprocessorMacros.Add(str);
					}

					options.mToolsetType = data.GetEnum<ToolsetType>("Toolset", ToolsetType.GetDefaultFor(platformType, isRelease));
					options.mBuildKind = data.GetEnum<BuildKind>("BuildKind", isTest ? .Test : .Normal);
					data.GetString("TargetTriple", options.mTargetTriple);
					data.GetString("TargetCPU", options.mTargetCPU);
					options.mBfSIMDSetting = data.GetEnum<BuildOptions.SIMDSetting>("BfSIMDSetting", .SSE2);
					options.mBfFloatingPointMode = data.GetEnum<BuildOptions.FloatingPointMode>("BfFloatingPointMode", .Precise);
					options.mBfFMASetting = data.GetEnum<BuildOptions.FMASetting>("BfFMASetting", .TargetDefault);
					if (platformType == .Windows)
                    	options.mBfOptimizationLevel = data.GetEnum<BuildOptions.BfOptimizationLevel>("BfOptimizationLevel", isRelease ? .O2 : (platformName == "Win64") ? .OgPlus : .O0);
					else
						options.mBfOptimizationLevel = data.GetEnum<BuildOptions.BfOptimizationLevel>("BfOptimizationLevel", isRelease ? .O2 : .O0);

					options.mLTOType = data.GetEnum<BuildOptions.LTOType>("LTOType", BuildOptions.LTOType.GetDefaultFor(platformType, isRelease));
					// SetupDefault's value for Wasi. Wasm's differs too, but changing it would change existing workspace files
					options.mAllocType = data.GetEnum<AllocType>("AllocType", ((isRelease) || (platformType == .Wasi)) ? .CRT : .Debug);
					data.GetString("AllocMalloc", options.mAllocMalloc);
					data.GetString("AllocFree", options.mAllocFree);

                    options.mEmitDebugInfo = data.GetEnum<BuildOptions.EmitDebugInfo>("EmitDebugInfo", .Yes);
                    options.mNoOmitFramePointers = data.GetBool("NoOmitFramePointers", false);
					options.mLargeStrings = data.GetBool("LargeStrings", false);
					options.mLargeCollections = data.GetBool("LargeCollections", false);
					options.mRuntimeKind = data.GetEnum<RuntimeKind>("RuntimeKind");
					options.mReflectKind = data.GetEnum<ReflectKind>("ReflectKind");
					options.mInitLocalVariables = data.GetBool("InitLocalVariables", false);
                    options.mRuntimeChecks = data.GetBool("RuntimeChecks", !isRelease);
                    options.mEmitDynamicCastCheck = data.GetBool("EmitDynamicCastCheck", !isRelease);
                    options.mEnableObjectDebugFlags = data.GetBool("EnableObjectDebugFlags", (!isRelease) && (platformType != .Wasi));
                    options.mEmitObjectAccessCheck = data.GetBool("EmitObjectAccessCheck", (!isRelease) && (platformType != .Wasi));
					options.mArithmeticCheck = data.GetBool("ArithmeticCheck", false);
                    options.mEnableRealtimeLeakCheck = data.GetBool("EnableRealtimeLeakCheck", (platformType == .Windows) && !isRelease);
                    options.mEnableSideStack = data.GetBool("EnableSideStack", (platformType == .Windows) && isParanoid);
					options.mAllowHotSwapping = data.GetBool("AllowHotSwapping", (platformType.SupportsHotSwapping) && (!isRelease));
					options.mAllocStackTraceDepth = data.GetInt("AllocStackTraceDepth", 1);

					options.mIncrementalBuild = data.GetBool("IncrementalBuild", !isRelease);
                    options.mIntermediateType = data.GetEnum<IntermediateType>("IntermediateType", .Object);

                    options.mCSIMDSetting = data.GetEnum<BuildOptions.SIMDSetting>("CSIMDSetting", .SSE2);
                    options.mCOptimizationLevel = data.GetEnum<COptimizationLevel>("COptimizationLevel", isRelease ? .O2 : .O0);

                    for (var projectName in data.Enumerate("ConfigSelections"))
                    {
						String expectConfig = configName;

						Project project = FindProject(scope String(projectName));
						if (isTest)
						{
							if (project != mProjects[0])
								expectConfig = "Debug";
						}

						var configSelection = new ConfigSelection();
						configSelection.mEnabled = data.GetBool("Enabled", true);
						configSelection.mConfig = new String();
						data.GetString("Config", configSelection.mConfig, expectConfig);
						configSelection.mPlatform = new String();
						data.GetString("Platform", configSelection.mPlatform, platformName);
						options.mConfigSelections[new .(projectName)] = configSelection;
                    }

					for (data.Enumerate("DistinctOptions"))
					{
						var typeOptions = new DistinctBuildOptions();
						typeOptions.Deserialize(data);
						options.mDistinctBuildOptions.Add(typeOptions);
					}
                }
            }

			for (var configNameSV in data.Enumerate("ExtraConfigs"))
			{
				String configName = new String(configNameSV);
				bool added = mConfigs.TryAdd(configName) case .Added(let keyPtr, let valuePtr);
				if (!added)
				{
					delete configName;
					continue;
				}

				Config config = new Config();
				*valuePtr = config;
			}

			for (data.Enumerate("ExtraPlatforms"))
			{
				String platformName = scope .();
				data.GetCurString(platformName);
				if (mExtraPlatforms.TryAdd(platformName, var entryPtr))
					*entryPtr = new String(platformName);
			}
        }

		public void FinishDeserialize(StructuredData data)
		{
			for (data.Enumerate("Locked"))
			{
				String projName = scope .();
				data.GetCurString(projName);
				let project = FindProject(projName);
				if (project != null)
					project.mLocked = true;
			}

			for (data.Enumerate("Unlocked"))
			{
				String projName = scope .();
				data.GetCurString(projName);
				let project = FindProject(projName);
				if (project != null)
					project.mLocked = false;
			}

			if (data.Contains("WorkspaceFolders"))
			{
				String projName = scope .(64);
				using (data.Open("WorkspaceFolders"))
				{
					for (var filterName in data.Enumerate())
					{
						WorkspaceFolder folder;
						WorkspaceFolder parentFolder = null;
						for (let part in filterName.Split('/'))
						{
							let index = mWorkspaceFolders.FindIndex(scope (folder) => part.CompareTo(folder.mName, true) == 0);
							if (index == -1)
							{
								folder = new WorkspaceFolder();
								folder.mName = new .(part);
								folder.mParent = parentFolder;
								mWorkspaceFolders.Add(folder);
							}
							else
							{
								folder = mWorkspaceFolders[index];
							}
							parentFolder = folder;
						}
						for (var value in data.Enumerate())
						{
							projName.Clear();
							data.GetCurString(projName);
							if (projName.Length > 0)
							{
								if (let project = FindProject(projName))
									folder.mProjects.Add(project);
							}
						}
					}
				}
			}
		}

        public void FixOptions()
        {
            for (var configKV in mConfigs)
            {
                for (var platformName in configKV.value.mPlatforms.Keys)
                {
                    FixOptions(configKV.key, platformName);
                }
            }
        }

		public void FixOptionsForPlatform(String platformName)
		{
		    for (var configKV in mConfigs)
		    {
		        FixOptions(configKV.key, platformName);
		    }
		}

        public void FixOptions(String configName, String platformName)
        {
			bool isTest = configName.Contains("Test");

			Config configVal;
			switch (mConfigs.TryAdd(configName))
			{
			case .Added(let keyPtr, let configPtr):
				*keyPtr = new String(configName);
				configVal = new Config();
				*configPtr = configVal;

			case .Exists(?, let configPtr):
				configVal = *configPtr;
			}

			Options options;
			switch (configVal.mPlatforms.TryAdd(platformName))
			{
			case .Added(let keyPtr, let optionsPtr):
				*keyPtr = new String(platformName);
				options = new Options();
				*optionsPtr = options;
				SetupDefault(options, configName, platformName);
			case .Exists(?, let optionsPtr):
				options = *optionsPtr;
			}
			
            for (var kv in options.mConfigSelections)
            {
				var project = FindProject(kv.key);
				if (project == null)
				{
					// Project no longer exists, remove
					delete kv.key;
					delete kv.value;
                    @kv.Remove();
                }
            }

            for (var project in mProjects)
            {
                ConfigSelection configSelection;
                options.mConfigSelections.TryGetValue(project.mProjectName, out configSelection);

                String findConfig = configName;
                String findPlatform = platformName;

				bool hadConfig = false;
				bool hadPlatform = false;

				if (isTest)
				{
					if ((project != mProjects[0]) &&
						(project.mGeneralOptions.mTargetType != .BeefTest))
					{
						findConfig = "Debug";
					}
				}

                if (configSelection != null)
                {
					hadConfig = project.mConfigs.ContainsKey(configSelection.mConfig);
                    if (hadConfig)
                    {
                        findConfig = configSelection.mConfig;
                        hadPlatform = project.mConfigs[configSelection.mConfig].mPlatforms.ContainsKey(configSelection.mPlatform);
                    }
                }

                if ((!hadConfig) || (!hadPlatform))
                {
					if (configSelection == null)
                    {
                        configSelection = new ConfigSelection();
						configSelection.mConfig = new String(findConfig);
						configSelection.mPlatform = new String(findPlatform);
						options.mConfigSelections[new .(project.mProjectName)] = configSelection;
						configSelection.mEnabled = true;
					}

					project.CreateConfig(findConfig, findPlatform);
                }
            }
        }

        public void WithProjectItems(delegate void(ProjectItem) func)
        {
            for (var project in mProjects)
            {
                project.WithProjectItems(scope (projectItem) =>
                    {
                        func(projectItem);
                    });                
            }
        }

		void FlattenCompileInstanceList()
		{
			if (mCompileInstanceList.Count == 0)
				return;

			var headCompileInstance = mCompileInstanceList[0];
			headCompileInstance.mIsReused = true;
			if (mCompileInstanceList.Count > 1)
			{
				for (var pair in headCompileInstance.mProjectItemCompileInstances)
				{
					var projectSource = pair.key;
					ProjectSourceCompileInstance bestEntry = null;
					for (int checkIdx = mCompileInstanceList.Count - 1; checkIdx >= 1; checkIdx--)
					{
						mCompileInstanceList[checkIdx].mProjectItemCompileInstances.TryGetValue(projectSource, out bestEntry);
						if (bestEntry != null)
							break;
					}
					if (bestEntry != null)
					{
						pair.value.Deref();
						bestEntry.mRefCount++;
						@pair.SetValue(bestEntry);
					}
				}

				while (mCompileInstanceList.Count > 1)
				{
					var compileInstanceList = mCompileInstanceList.PopBack();
					delete compileInstanceList;
				}

				for (var pair in headCompileInstance.mProjectItemCompileInstances)
				{
					Debug.Assert(pair.value.mRefCount == 1);
				}
			}
		}

        public void SetupProjectCompileInstance(bool isHotReload)
        {
            using (mMonitor.Enter())
            {                
                if ((!isHotReload) && (mCompileInstanceList.Count > 0))
				{
					// Only keep the most recent one if we're just doing a normal compile
					FlattenCompileInstanceList();
					return;
				}
                CompileInstance compileInstance = new CompileInstance();
                mCompileInstanceList.Add(compileInstance);                
            }
        }

        public int GetHighestSuccessfulCompileIdx()
        {
            using (mMonitor.Enter())
            {
                int checkIdx = mCompileInstanceList.Count - 1;
                while (checkIdx >= 0)
                {
                    CompileInstance compileInstance = mCompileInstanceList[checkIdx];
                    if (compileInstance.mCompileResult == .Success)
                        return checkIdx;
                    checkIdx--;
                }
                return -1;
            }
        }

        public int GetHighestCompileIdx()
        {
            using (mMonitor.Enter())
            {
                return mCompileInstanceList.Count - 1;
            }            
        }

		public void ProjectSourceRemoved(ProjectSource projectSource)
		{
			for (var compileInstance in mCompileInstanceList)
			{
				if (compileInstance.mProjectItemCompileInstances.GetAndRemove(projectSource) case .Ok((?, let compileInstance)))
				{
					compileInstance?.Deref();
				}
			}
		}

        public void ProjectSourceCompiled(ProjectSource projectSource, String source, SourceHash sourceHash, IdSpan sourceCharIdData, bool canMoveSourceString = false)
        {
            using (mMonitor.Enter())
            {
                if (mCompileInstanceList.Count == 0)
                    return;
                var compileInstance = mCompileInstanceList[mCompileInstanceList.Count - 1];

				Debug.Assert(sourceCharIdData.mLength > 0);
                var projectSourceCompileInstance = new ProjectSourceCompileInstance();
                projectSourceCompileInstance.mSource = new String();
				if (canMoveSourceString)
					source.MoveTo(projectSourceCompileInstance.mSource, true);
				else
					projectSourceCompileInstance.mSource.Set(source);
				projectSourceCompileInstance.mSourceHash = sourceHash;
                projectSourceCompileInstance.mSourceCharIdData = sourceCharIdData.Duplicate();

				ProjectItem* keyPtr;
				ProjectSourceCompileInstance* compileInstancePtr;
				if (compileInstance.mProjectItemCompileInstances.TryAdd(projectSource, out keyPtr, out compileInstancePtr))
				{
					*keyPtr = projectSource;
					*compileInstancePtr = projectSourceCompileInstance;
				}
				else
				{
					(*compileInstancePtr).Deref();
					*compileInstancePtr = projectSourceCompileInstance;
				}
            }
        }

        public ProjectSourceCompileInstance GetProjectSourceCompileInstance(ProjectSource projectSource, int compileInstanceIdx)
        {
			int useCompileInstanceIdx = compileInstanceIdx;

            using (mMonitor.Enter())
            {
                if (mCompileInstanceList.Count == 0)
                    return null;
                if (useCompileInstanceIdx == -1)
                    useCompileInstanceIdx = GetHighestCompileIdx();
                var compileInstance = mCompileInstanceList[useCompileInstanceIdx];

                ProjectSourceCompileInstance projectSourceCompileInstance;
                if ((!compileInstance.mProjectItemCompileInstances.TryGetValue(projectSource, out projectSourceCompileInstance)) && (useCompileInstanceIdx > 0))
				{
					for (int checkIdx = useCompileInstanceIdx - 1; checkIdx >= 0; checkIdx--)
					{
						var checkCompileInstance = mCompileInstanceList[checkIdx];
						if (checkCompileInstance.mProjectItemCompileInstances.TryGetValue(projectSource, out projectSourceCompileInstance))
							break;
					}

					// Add it to the index we were looking at for faster lookup next time (even if nothing was found)
					if (projectSourceCompileInstance != null)
						projectSourceCompileInstance.mRefCount++;
					compileInstance.mProjectItemCompileInstances[projectSource] = projectSourceCompileInstance;
				}
                return projectSourceCompileInstance;
            }
        }

        public int32 GetProjectSourceCharId(ProjectSource projectSource, int compileInstanceIdx, int line, int column)
        {
            using (mMonitor.Enter())
            {
                if (mCompileInstanceList.Count == 0)
                    return -1;                

                ProjectSourceCompileInstance projectSourceCompileInstance = GetProjectSourceCompileInstance(projectSource, compileInstanceIdx);
                if (projectSourceCompileInstance != null)
                {
					projectSourceCompileInstance.mSourceCharIdData.Prepare();
                    int encodeIdx = 0;
                    int spanLeft = 0;
                    int32 charId = 1;

                    int curLine = 0;
                    int curColumn = 0;
                    int charIdx = 0;
                    while (true)
                    {     
                        while (spanLeft == 0)
                        {
                            if (projectSourceCompileInstance.mSourceCharIdData.IsEmpty)
                            {
                                spanLeft = (int32)projectSourceCompileInstance.mSource.Length;
                                continue;
                            }

                            int32 cmd = Utils.DecodeInt(projectSourceCompileInstance.mSourceCharIdData.mData, ref encodeIdx);
                            if (cmd > 0)
                                charId = cmd;
                            else
                                spanLeft = -cmd;
                            if (cmd == 0)
                                return 0;
                        }
                                                
                        char8 c = projectSourceCompileInstance.mSource[charIdx++];

                        if (curLine == line)
                        {
                            if (curColumn == column)
                                return charId;
                            // For column == -1, use first non-whitespace char
                            if ((column == -1) && (!c.IsWhiteSpace))
                                return charId;
                        }

                        if (c == '\n')
                        {
                            if (curLine == line)
                                return charId;
                            curLine++;
                            curColumn = 0;
                        }
                        else
                            curColumn++;
                        spanLeft--;
                        charId++;
                    }
                }

                return -1;
            }
        }

        public IdSpan GetProjectSourceSelectionCharIds(ProjectSource projectSource, int compileInstanceIdx, int defLineStart, int defLineEnd, out int32 charIdStart, out int32 charIdEnd)
        {
            using (mMonitor.Enter())
            {
				int useCompileInstanceIdx = compileInstanceIdx;

                charIdStart = -1;
                charIdEnd = -1;

                if (mCompileInstanceList.Count == 0)
                    return IdSpan();

                if (useCompileInstanceIdx == -1)
                    useCompileInstanceIdx = GetHighestCompileIdx();

                ProjectSourceCompileInstance projectSourceCompileInstance = GetProjectSourceCompileInstance(projectSource, compileInstanceIdx);
                if (projectSourceCompileInstance != null)
                {
					projectSourceCompileInstance.mSourceCharIdData.Prepare();
                    int encodeIdx = 0;
                    int spanLeft = 0;
                    int32 charId = 0;

                    int curLine = 0;                    
                    int charIdx = 0;
                    while (true)
                    {
                        while (spanLeft == 0)
                        {
                            if (projectSourceCompileInstance.mSourceCharIdData.mData == null)
                            {
                                spanLeft = (int32)projectSourceCompileInstance.mSource.Length;
                                continue;
                            }

                            int32 cmd = Utils.DecodeInt(projectSourceCompileInstance.mSourceCharIdData.mData, ref encodeIdx);
                            if (cmd > 0)
                                charId = cmd;
                            else
                                spanLeft = -cmd;
                            if (cmd == 0)
                                break;
                        }

                        if (charIdx >= projectSourceCompileInstance.mSource.Length)
                            return IdSpan();

                        char8 c = projectSourceCompileInstance.mSource[charIdx++];

                        if (curLine == defLineStart)
                        {
                            if (!c.IsWhiteSpace)
                            {
                                if (charIdStart == -1)
                                    charIdStart = charId;
                            }
                        }
                        else if (curLine == defLineEnd)
                        {
                            charIdEnd = charId;
                        }
                        else if (curLine > defLineEnd)
                        {
                            break;                            
                        }

                        if (c == '\n')
                            curLine++;
                        spanLeft--;
                        charId++;
                    }
                }

                if ((charIdStart != -1) && (charIdEnd != -1))
                    return projectSourceCompileInstance.mSourceCharIdData;
                return IdSpan();
            }
        }

        public Result<void> GetProjectSourceSection(ProjectSource projectSource, int32 compileInstanceIdx, int32 defLineStart, int32 defLineEnd, String outSourceSection)
        {
            var projectSourceCompileInstance = GetProjectSourceCompileInstance(projectSource, compileInstanceIdx);
            if (projectSourceCompileInstance == null)
                return .Err;

            int32 startIdx = -1;            
            
            int32 curLine = 0;            
            int32 charIdx = 0;
            while (charIdx < projectSourceCompileInstance.mSource.Length)
            {
                char8 c = projectSourceCompileInstance.mSource[charIdx++];
                
                if (c == '\n')
                {
                    if (curLine == defLineStart)
                        startIdx = charIdx;
                    if (curLine == defLineEnd + 1)
                    {
                        charIdx--;
                        break;
                    }

                    curLine++;                    
                }
            }

            if (startIdx == -1)
                return .Err;

            outSourceSection.Append(projectSourceCompileInstance.mSource, startIdx, charIdx - startIdx);
			return .Ok;
        }    

        public bool GetProjectSourceCharIdPosition(ProjectSource projectSource, int compileInstanceIdx, int findCharId, ref int line, ref int column)
        {
            using (mMonitor.Enter())
            {                
                if (mCompileInstanceList.Count == 0)
                    return true; // Allow it through - for the run-without-compiling case
                
                ProjectSourceCompileInstance projectSourceCompileInstance = GetProjectSourceCompileInstance(projectSource, compileInstanceIdx);
                if (projectSourceCompileInstance != null)
                {
					projectSourceCompileInstance.mSourceCharIdData.Prepare();

                    int curLine = 0;
                    int curColumn = 0;

                    int encodeIdx = 0;
                    int spanLeft = 0;
                    int charId = 0;
                    
                    int charIdx = 0;
                    while (true)
                    {
                        while (spanLeft == 0)
                        {
                            if (projectSourceCompileInstance.mSourceCharIdData.mData == null)
                            {
                                spanLeft = (int32)projectSourceCompileInstance.mSource.Length;
                                continue;
                            }

                            int cmd = Utils.DecodeInt(projectSourceCompileInstance.mSourceCharIdData.mData, ref encodeIdx);
                            if (cmd > 0)
                                charId = cmd;
                            else
                                spanLeft = -cmd;
                            if (cmd == 0)
                                return false;
                        }

                        if (charId == findCharId)
                        {
                            line = curLine;
                            column = curColumn;
                            return true;
                        }
                        
                        char8 c = projectSourceCompileInstance.mSource[charIdx++];
                        if (c == '\n')
                        {                            
                            curLine++;
                            curColumn = 0;
                        }
                        else
                            curColumn++;
                        spanLeft--;
                        charId++;
                    }
                }

                return false;                
            }
        }

        public void StoppedRunning()
        {
            FlattenCompileInstanceList();
        }        
    }
}
