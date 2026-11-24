// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

class UBlueprint;

/** Parsed static mesh entry extracted from level clipboard T3D or selected level actors. */
struct TEREDITOR_API FTerImportedMeshPiece
{
	FString Label;
	FSoftObjectPath MeshPath;
	FTransform WorldTransform = FTransform::Identity;
	TArray<FSoftObjectPath> OverrideMaterials;
};

/**
 * Pastes or imports level StaticMeshActors into an Actor/ShantyHouse Blueprint with meshes, transforms,
 * and override materials preserved (appending into SCS components and updating ShantyHouse bounds/tags).
 */
class TEREDITOR_API FTerBlueprintLevelPasteTool
{
public:
	static void RegisterMenus();

	static bool ParseLevelClipboardT3D(const FString& ClipboardText, TArray<FTerImportedMeshPiece>& OutPieces);
	static bool GatherSelectedLevelMeshes(TArray<FTerImportedMeshPiece>& OutPieces);
	static int32 AppendPiecesToBlueprint(UBlueprint* Blueprint, const TArray<FTerImportedMeshPiece>& Pieces, bool bNormalizeToOrigin = true);

	static void ExecutePasteFromClipboard(UBlueprint* Blueprint);
	static void ExecuteImportFromLevelSelection(UBlueprint* Blueprint);
};
