using UnrealBuildTool;

public class NKMLocalizationEditor : ModuleRules
{
	public NKMLocalizationEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"NKMLocalization"
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"AssetRegistry",
				"BlueprintGraph",
				"DesktopPlatform",
				"GraphEditor",
				"InputCore",
				"Json",
				"LevelEditor",
				"Localization",
				"Slate",
				"SlateCore",
				"SourceControl",
				"ToolMenus",
				"TranslationEditor",
				"UnrealEd",
				"UMG",
				"UMGEditor",
				"Kismet",
				"PropertyEditor",
				"WorkspaceMenuStructure"
			}
		);
	}
}
