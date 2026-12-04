// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class TerGame : ModuleRules
{
	public TerGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.AddRange(
			new string[] {
				"TerGame"
			}
		);
		
		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"PhysicsCore",
				"GameplayTags",
				"GameplayAbilities",
				"GameplayTasks",
				"NiagaraAnimNotifies",
				"EnhancedInput",
                "GameFeatures",
                "CommonLoadingScreen",
                "ModularGameplay",
                "ModularGameplayActors",
                "Projects",
				
				"GameplayMessageRuntime",
				"InputCore",

				"AIModule",
				"MotionWarping",
				"NavigationSystem",
				"StateTreeModule",
				"GameplayStateTreeModule",
				"DeveloperSettings",
				"NKMLocalization",
				"TerUI",
                "FieldNotification",
                "ModelViewViewModel",

				"LevelSequence",
				"MovieScene",
				"CinematicCamera",
				"Text3D",
				"AnimGraphRuntime",
				"AnimationCore",
				"PCG",
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[] 
			{
				"Json",
				"JsonUtilities",
				"AnimGraphRuntime",  // FAnimNode_RigidBody (tail sheath load)
				"AnimationCore",  // FABRIK (wing IK)
				"InputCore",
				"Slate",
				"SlateCore",
				"EngineSettings",
				"UMG",
                "CommonUI",
				"CommonInput",
				"AudioMixer",
				"PhysicsCore",
				"ApplicationCore",
				"NetCore",
				"ModularGameplay",
				"ModularGameplayActors",
				"Niagara",
				"RenderCore",
				"Renderer",
				"RHI",
				"TerPaintShaders",
				"GeometryCore",
				"GeometryFramework",
				"GeometryCollectionEngine",
				"CableComponent",
				"Landscape",
				"ImageCore",           // wet-zone footstep puddle noise (texture CPU copy)
				"ControlRig",          // VR mocap pawn (Cinematic/VRMocap)
				"HeadMountedDisplay",  // VR mocap pawn: motion controllers, HMD pose
			}
		);

		// Uncomment if you are using Slate UI
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "StateTreeEditorModule", "StateTreeDeveloper", "PropertyBindingUtils", "UnrealEd", "Foliage", "AssetRegistry", "MeshConversion", "MeshDescription", "StaticMeshDescription",
				"AnimGraph", "BlueprintGraph", "NiagaraEditor"});
			PrivateDependencyModuleNames.AddRange(new string[] { "TakeRecorder", "TakesCore" }); // VR mocap pawn: record toggle
			PrivateDependencyModuleNames.AddRange(new string[] { "LevelEditor", "LevelSequenceEditor" }); // cinematic text editor preview
		}
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
