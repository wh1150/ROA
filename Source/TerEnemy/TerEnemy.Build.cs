using UnrealBuildTool;

public class TerEnemy : ModuleRules
{
	public TerEnemy(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.AddRange(
			new string[] {
				"TerEnemy"
			}
		);
		
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"TerGame",
			"AIModule",
			"GameplayTags",
			"GameplayAbilities",
			"GameplayTasks",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"MotionWarping",
			"ModularGameplayActors",
			"ControlRig",
			"RigVM",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"GameplayMessageRuntime",
			"NavigationSystem",
			"Niagara"
		});
	}
}
