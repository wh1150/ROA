using UnrealBuildTool;

public class TerAnimationGraph : ModuleRules
{
	public TerAnimationGraph(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "AnimGraph", "BlueprintGraph", "TerGame"
		});
	}
}
