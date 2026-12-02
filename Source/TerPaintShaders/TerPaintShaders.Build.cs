using UnrealBuildTool;

public class TerPaintShaders : ModuleRules
{
	public TerPaintShaders(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.Add("Core");
		PrivateDependencyModuleNames.AddRange(new[] { "Engine", "RHI", "RenderCore", "Renderer" });
	}
}
