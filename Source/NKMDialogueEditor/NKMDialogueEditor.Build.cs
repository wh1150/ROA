using UnrealBuildTool;

public class NKMDialogueEditor : ModuleRules
{
	public NKMDialogueEditor(ReadOnlyTargetRules Target) : base(Target)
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
				"DirectoryWatcher",
				"EditorStyle",
				"GraphEditor",
				"DeveloperSettings",
				"InputCore",
				"Json",
				"LevelEditor",
				"NKMLocalizationEditor",
				"PropertyEditor",
				"Projects",
				"Slate",
				"SlateCore",
				"SourceControl",
				"ToolMenus",
				"UnrealEd"
			});
	}
}
