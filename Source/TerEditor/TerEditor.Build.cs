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
			"GeometryCore",
			"GeometryFramework",
			"MeshDescription",
			"StaticMeshDescription",
			"SkeletalMeshDescription",
			"MaterialEditor",
			"BlueprintGraph",
			"ImageCore",
			"ImageWrapper",
			"PCG",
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
			"AnimGraphRuntime"
		});
	}
}
