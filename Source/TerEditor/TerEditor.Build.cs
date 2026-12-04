// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class TerEditor : ModuleRules
{
	public TerEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"EditorSubsystem",
			"TerGame",
			"TerEnemy",
			"GoogleSheetLoader"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"DeveloperSettings",
			"HTTP",
			"Json",
			"EditorFramework",
			"DataValidation",
			"MessageLog",
			"GeometryCore",
			"GeometryFramework",
			"MeshDescription",
			"StaticMeshDescription",
			"SkeletalMeshDescription",
			"MaterialEditor",
			"BlueprintGraph",
			"ImageCore",
			"ImageWrapper",
			"Kismet",
			"SubobjectDataInterface",
			"SubobjectEditor",
			"ApplicationCore",
			"PCG",
			"Json",
			"GameplayTags",
			"NiagaraAnimNotifies",
			"Niagara",
			"NiagaraEditor",
			"UnrealEd",
			"GameplayAbilities",
			"MotionWarping",
			"NavigationSystem",
			"Projects",
			"Slate",
			"SlateCore",
			"PropertyEditor",
			"AssetTools",
			"AssetRegistry",
			"ToolMenus",
			"InputCore",
			"Sequencer",
			"SequencerCore",
			"CurveEditor",
			"MovieScene",
			"MovieSceneTracks",
			"LevelSequence",
			"UMG",
			"UMGEditor",
			"PhysicsUtilities",
			"AnimGraph",
			"Landscape",
			"TerAnimationGraph",
			"AnimGraphRuntime"
		});
	}
}
