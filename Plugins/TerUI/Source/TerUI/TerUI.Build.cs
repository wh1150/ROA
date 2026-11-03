using UnrealBuildTool;

public class TerUI : ModuleRules
{
	public TerUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"GameplayTags",
				"GameplayMessageRuntime",
				"UMG",
				"CommonUI",
				"DeveloperSettings",
				"UIExtension"
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"CommonInput",
				"EnhancedInput",
				"InputCore",
				"Slate",
				"SlateCore",
				"MovieScene"
			}
		);
	}
}
