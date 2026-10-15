using UnrealBuildTool;

public class TerSugetCustomization : ModuleRules
{
	public TerSugetCustomization(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UMG", "ModularGameplay", "TerGame" });
		PrivateDependencyModuleNames.AddRange(new[] { "InputCore", "Slate", "SlateCore", "RHI", "RenderCore", "TerPaintShaders", "GameFeatures" });
	}
}
