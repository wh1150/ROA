// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

class AStaticMeshActor;
class UBlueprint;
class UWorld;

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

	/** Gathers StaticMesh / InstancedStaticMesh pieces selected in the Blueprint Editor's Components panel (Relative transform preserved). */
	static bool GatherSelectedBlueprintMeshes(UBlueprint* Blueprint, TArray<FTerImportedMeshPiece>& OutPieces);
	/** Serializes mesh pieces into Unreal Level Editor clipboard T3D text (pasteable via Ctrl+V / Paste Here). */
	static FString BuildLevelClipboardT3D(const TArray<FTerImportedMeshPiece>& Pieces);
	/** Spawns individual StaticMeshActors in World for each piece, preserving transform and override materials. */
	static int32 SpawnPiecesInLevel(UWorld* World, const TArray<FTerImportedMeshPiece>& Pieces,
		const FTransform& BaseTransform = FTransform::Identity, FName FolderPath = NAME_None,
		TArray<AStaticMeshActor*>* OutSpawnedActors = nullptr);

	static void ExecutePasteToLevel(UBlueprint* Blueprint);
	static void ExecuteCopyToClipboard(UBlueprint* Blueprint);
};
