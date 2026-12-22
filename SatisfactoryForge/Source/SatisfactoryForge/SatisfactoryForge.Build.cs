using System.IO;
using UnrealBuildTool;

public class SatisfactoryForge : ModuleRules
{
	public SatisfactoryForge(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject",
			"Engine",
			"InputCore",
			"Projects",
			"SlateCore", "Slate", "UMG",
			"RenderCore", "RHI",
			"Json", "JsonUtilities",
			"DummyHeaders",
			"FactoryGame",
			"SML"
		});

		if (Target.Type != TargetRules.TargetType.Server)
		{
			PrivateDependencyModuleNames.AddRange(new string[] {
				"ApplicationCore",
				"HTTPServer",
				"ImageWrapper",
				"Sockets",
				"Networking"
			});

			string WebView2Root = Path.Combine(PluginDirectory, "Source", "ThirdParty", "WebView2");
			string WebView2Include = Path.Combine(WebView2Root, "include");
			if (Directory.Exists(WebView2Include))
			{
				PrivateIncludePaths.Add(WebView2Include);
			}

			if (Target.Platform == UnrealTargetPlatform.Win64)
			{
				string LoaderDll = Path.Combine(WebView2Root, "x64", "WebView2Loader.dll");
				if (File.Exists(LoaderDll))
				{
					RuntimeDependencies.Add(LoaderDll, StagedFileType.NonUFS);
				}
			}

			// Stage mod icon for SML Mods menu
			string ModIcon = Path.Combine(PluginDirectory, "Resources", "Icon128.png");
			if (File.Exists(ModIcon))
			{
				RuntimeDependencies.Add(ModIcon, StagedFileType.NonUFS);
			}

			// Stage bundled offline Satisfactory Forge web app (Resources/WebApp/**) as NonUFS files
			string WebAppDir = Path.Combine(PluginDirectory, "Resources", "WebApp");
			if (Directory.Exists(WebAppDir))
			{
				foreach (string FilePath in Directory.GetFiles(WebAppDir, "*", SearchOption.AllDirectories))
				{
					RuntimeDependencies.Add(FilePath, StagedFileType.NonUFS);
				}
			}
		}
	}
}
