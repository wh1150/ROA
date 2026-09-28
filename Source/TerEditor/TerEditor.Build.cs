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
			"TerGame"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"EditorFramework",
			"GeometryCore",
			"GeometryFramework",
			"ImageCore",
			"ImageWrapper",
			"UnrealEd",
			"Projects"
		});
	}
}
