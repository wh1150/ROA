#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "TerCameraOcclusionSubsystem.generated.h"

class ULevel;
class UStaticMeshComponent;

/** Owns temporary render-pass overrides for the local gameplay camera. */
UCLASS()
class TERGAME_API UTerCameraOcclusionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void Update(const FVector& CameraLocation, const FVector& PivotLocation, bool bActive, float DeltaTime);

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

private:
	struct FHiddenMesh
	{
		double RestoreAfter = 0.0;
		bool bRenderInMainPass = false;
		bool bRenderInDepthPass = false;
	};

	void HandleLevelAdded(ULevel* Level, UWorld* World);
	void HandleLevelRemoving(ULevel* Level, UWorld* World);
	void HandleWorldTearDown(UWorld* World);
	void HandleWorldTickEnd(UWorld* World, ELevelTick TickType, float DeltaTime);
	void RegisterLevel(ULevel& Level);
	void ClearLevels();
	void StopWatchingIfRestored();
	void RestoreAll();
	static void RestoreMesh(const TWeakObjectPtr<UStaticMeshComponent>& Mesh, const FHiddenMesh& Saved);

	TMap<TWeakObjectPtr<ULevel>, TArray<TWeakObjectPtr<UStaticMeshComponent>>> LevelCandidates;
	TMap<TWeakObjectPtr<UStaticMeshComponent>, FHiddenMesh> HiddenMeshes;
	int32 CandidateCount = 0;
	uint64 LastUpdateFrame = 0;
	FDelegateHandle WorldTickEndHandle;
};
