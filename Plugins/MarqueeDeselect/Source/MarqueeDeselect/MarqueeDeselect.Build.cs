using UnrealBuildTool;

public class MarqueeDeselect : ModuleRules
{
	public MarqueeDeselect(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"InputCore",
			"Slate",
			"SlateCore",
			"UnrealEd",
			"LevelEditor",
			"Kismet",
			"EditorFramework",
			"SubobjectEditor",
			"SubobjectDataInterface",
			"EditorInteractiveToolsFramework",
			"TypedElementFramework",
			"TypedElementRuntime",
		});

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.Add("user32.lib");
		}
	}
}
