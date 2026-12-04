// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "EditorSubsystem.h"
#include "Rendering/TerMeshBlendTypes.h"
#include "TerMeshBlendEditorSubsystem.generated.h"

class ATerMeshBlendVolume;
class UWorld;

USTRUCT(BlueprintType)
struct TEREDITOR_API FTerMeshBlendBakeReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MeshBlend")
	int32 VolumeCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MeshBlend")
	int32 AssignedComponents = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MeshBlend")
	int32 LandscapeComponents = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MeshBlend")
	int32 SkippedComponents = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MeshBlend")
	int32 ConflictCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MeshBlend")
	int32 SplitHouses = 0;
};

/**
 * Editor-only subsystem for assigning non-conflicting MeshBlend Custom Stencil IDs
 * inside designated ATerMeshBlendVolume regions without disturbing unrelated actors
 * or reserved stencil bands (192..255).
 */
UCLASS()
class TEREDITOR_API UTerMeshBlendEditorSubsystem : public UEditorSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Ter|MeshBlend")
	FTerMeshBlendBakeReport BakeVolume(ATerMeshBlendVolume* Volume);

	UFUNCTION(BlueprintCallable, Category = "Ter|MeshBlend")
	FTerMeshBlendBakeReport BakeVolumes(const TArray<ATerMeshBlendVolume*>& Volumes);

	UFUNCTION(BlueprintCallable, Category = "Ter|MeshBlend")
	int32 ClearVolume(ATerMeshBlendVolume* Volume);

	UFUNCTION(BlueprintCallable, Category = "Ter|MeshBlend")
	int32 ClearAllLoadedMeshBlendStencils(UWorld* World);

	UFUNCTION(BlueprintCallable, Category = "Ter|MeshBlend")
	int32 SetSelectedActorsBlendSize(ETerMeshBlendSize BlendSize);

	UFUNCTION(BlueprintCallable, Category = "Ter|MeshBlend")
	int32 ExcludeSelectedActors();

	UFUNCTION(BlueprintCallable, Category = "Ter|MeshBlend")
	int32 ClearSelectedActorsBlendTags();

private:
	void HandleBakeVolumeRequested(ATerMeshBlendVolume* Volume);
	void HandleClearVolumeRequested(ATerMeshBlendVolume* Volume);
};
