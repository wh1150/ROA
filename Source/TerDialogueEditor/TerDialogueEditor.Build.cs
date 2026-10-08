using UnrealBuildTool;

public class TerDialogueEditor : ModuleRules
{
	public TerDialogueEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"GameplayTags",
				"NKMLocalization",
				"TerGame"
			});

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"AssetRegistry",
				"ApplicationCore",
				"DirectoryWatcher",
				"EditorStyle",
				"GraphEditor",
				"DeveloperSettings",
				"DesktopPlatform",
				"InputCore",
				"Json",
				"LevelEditor",
				"NKMLocalizationEditor",
				"PropertyEditor",
				"StructUtilsEditor",
				"Projects",
				"Slate",
				"SlateCore",
				"SourceControl",
				"ToolMenus",
				"UnrealEd"
			});
	}
}
