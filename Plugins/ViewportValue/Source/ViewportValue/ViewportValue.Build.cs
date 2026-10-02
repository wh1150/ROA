using UnrealBuildTool;

public class ViewportValue : ModuleRules
{
    public ViewportValue(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[]
        {
            "Core", "CoreUObject", "Engine", "UnrealEd", "LevelEditor", "Slate",
            "SlateCore", "InputCore", "Projects", "Renderer", "RenderCore", "RHI"
        });
    }
}
