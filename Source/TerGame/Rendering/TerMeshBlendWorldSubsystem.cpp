// Copyright Epic Games, Inc. All Rights Reserved.

#include "Rendering/TerMeshBlendWorldSubsystem.h"

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Rendering/TerMeshBlendSceneViewExtension.h"
#include "Rendering/TerMeshBlendVolume.h"
#include "SceneViewExtension.h"

bool UTerMeshBlendWorldSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game
		|| WorldType == EWorldType::PIE
		|| WorldType == EWorldType::Editor
		|| WorldType == EWorldType::EditorPreview;
}

void UTerMeshBlendWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (GEngine)
	{
		SceneViewExtension = FSceneViewExtensions::NewExtension<FTerMeshBlendSceneViewExtension>(GetWorld());
	}
}

void UTerMeshBlendWorldSubsystem::Deinitialize()
{
	SceneViewExtension.Reset();
	RegisteredVolumes.Reset();
	Super::Deinitialize();
}

void UTerMeshBlendWorldSubsystem::RegisterVolume(ATerMeshBlendVolume* Volume)
{
	if (!IsValid(Volume))
	{
		return;
	}
	RegisteredVolumes.RemoveAll([](const TWeakObjectPtr<ATerMeshBlendVolume>& Ptr)
	{
		return !Ptr.IsValid();
	});
	RegisteredVolumes.AddUnique(Volume);
}

void UTerMeshBlendWorldSubsystem::UnregisterVolume(ATerMeshBlendVolume* Volume)
{
	RegisteredVolumes.RemoveAll([Volume](const TWeakObjectPtr<ATerMeshBlendVolume>& Ptr)
	{
		return !Ptr.IsValid() || Ptr.Get() == Volume;
	});
}

TArray<ATerMeshBlendVolume*> UTerMeshBlendWorldSubsystem::GetActiveVolumes() const
{
	TArray<ATerMeshBlendVolume*> Result;
	for (const TWeakObjectPtr<ATerMeshBlendVolume>& Ptr : RegisteredVolumes)
	{
		if (ATerMeshBlendVolume* Volume = Ptr.Get(); IsValid(Volume) && Volume->bEnabled)
		{
			Result.Add(Volume);
		}
	}
	Result.Sort([](const ATerMeshBlendVolume& A, const ATerMeshBlendVolume& B)
	{
		return A.Priority > B.Priority;
	});
	return Result;
}

TArray<FTerMeshBlendVolumeSnapshot> UTerMeshBlendWorldSubsystem::GatherActiveVolumeSnapshots() const
{
	TArray<FTerMeshBlendVolumeSnapshot> Snapshots;
	for (const TWeakObjectPtr<ATerMeshBlendVolume>& Ptr : RegisteredVolumes)
	{
		const ATerMeshBlendVolume* Volume = Ptr.Get();
		if (!IsValid(Volume) || !Volume->bEnabled || !Volume->BoundsBox)
		{
			continue;
		}
		FTerMeshBlendVolumeSnapshot& Snapshot = Snapshots.AddDefaulted_GetRef();
		const FTransform WorldTransform = Volume->BoundsBox->GetComponentTransform();
		Snapshot.WorldToLocal = FMatrix44f(WorldTransform.ToInverseMatrixWithScale());
		Snapshot.HalfExtent = FVector3f(Volume->BoundsBox->GetUnscaledBoxExtent());
		Snapshot.FadeDistance = FMath::Max(0.0f, Volume->FadeDistance);
		Snapshot.Priority = Volume->Priority;
		Snapshot.WorldBounds = Volume->GetWorldBounds();
	}
	Snapshots.Sort([](const FTerMeshBlendVolumeSnapshot& A, const FTerMeshBlendVolumeSnapshot& B)
	{
		return A.Priority > B.Priority;
	});
	return Snapshots;
}
