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
			"GameFeatures",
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
			"DeveloperSettings",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"GameplayMessageRuntime",
			"NavigationSystem",
			"ProceduralMeshComponent",
			"PhysicsCore",
			"Niagara"
		});
	}
}
