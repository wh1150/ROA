// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerMeshBlendWorldSubsystem.generated.h"

class ATerMeshBlendVolume;
class FTerMeshBlendSceneViewExtension;

struct FTerMeshBlendVolumeSnapshot
{
	FMatrix44f WorldToLocal = FMatrix44f::Identity;
	FVector3f HalfExtent = FVector3f::ZeroVector;
	float FadeDistance = 100.0f;
	int32 Priority = 0;
	FBox WorldBounds = FBox(ForceInit);
};

/**
 * Tracks active ATerMeshBlendVolume instances per UWorld so render passes can
 * skip work completely outside designated volumes.
 */
UCLASS()
class TERGAME_API UTerMeshBlendWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void RegisterVolume(ATerMeshBlendVolume* Volume);
	void UnregisterVolume(ATerMeshBlendVolume* Volume);

	TArray<ATerMeshBlendVolume*> GetActiveVolumes() const;
	TArray<FTerMeshBlendVolumeSnapshot> GatherActiveVolumeSnapshots() const;

private:
	TArray<TWeakObjectPtr<ATerMeshBlendVolume>> RegisteredVolumes;
	TSharedPtr<FTerMeshBlendSceneViewExtension, ESPMode::ThreadSafe> SceneViewExtension;
};
