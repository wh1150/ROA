using UnrealBuildTool;
using System.IO;

public class NKMLocalization : ModuleRules
{
	public NKMLocalization(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.Add("Json");

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"AssetRegistry",
				"Core",
				"CoreUObject",
				"DeveloperSettings",
				"Engine"
			});

		// Custom Ter localization roots are outside UAT's built-in Content/Localization scan.
		// Explicit receipt entries keep authoring data and translator files out of shipped builds.
		if (Target.ProjectFile != null)
		{
			string Root = Path.Combine(Target.ProjectFile.Directory.FullName, "Content", "Ter", "Localization", "Targets");
			if (Directory.Exists(Root))
			{
				foreach (string File in Directory.GetFiles(Root, "*", SearchOption.AllDirectories))
				{
					string Extension = Path.GetExtension(File);
					if (Extension == ".locres" || Extension == ".locmeta") { RuntimeDependencies.Add(File, StagedFileType.UFS); }
				}
			}
		}
	}
}
