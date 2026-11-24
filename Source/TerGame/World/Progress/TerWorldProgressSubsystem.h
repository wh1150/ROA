#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "UObject/PrimaryAssetId.h"
#include "World/Progress/TerWorldProgressTypes.h"
#include "TerWorldProgressSubsystem.generated.h"

class UTerGlobalWorldProgressSubsystem;
class UTerWorldProgressComponent;

DECLARE_MULTICAST_DELEGATE(FTerWorldProgressSnapshotReady);

/** Current-map BP facade, actor registry and development settings for game-instance-owned progress. */
UCLASS(BlueprintType)
class TERGAME_API UTerWorldProgressSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

	/** GameMode calls this before opening the existing PlayerState-owned save runtime. */
	bool RegisterSaveSection();
	void BeginGameplayRuntime();

	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	bool IsProgressReady() const;

	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	FString GetCurrentMapPackage() const;

	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	bool IsCompleted(const FTerWorldProgressKey& Key) const;

	/** Returns true only when a new completion was recorded. */
	UFUNCTION(BlueprintCallable, Category="Ter|World Progress")
	bool RecordCompleted(const FTerWorldProgressKey& Key);

	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	FGuid GetLastRestId() const;

	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	FTerWorldProgressRestPoint GetLastRestPoint() const;

	UFUNCTION(BlueprintCallable, Category="Ter|World Progress")
	bool SetLastRestId(FGuid Id);

	/** Development override: preserves saved records, but ignores completion reads and writes. Not saved. */
	UFUNCTION(BlueprintCallable, Category="Ter|World Progress")
	void SetIgnoreCompletedProgress(bool bIgnore);

	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	bool GetIgnoreCompletedProgress() const { return bIgnoreCompletedProgress; }

	/** Returns a currently loaded placed participant, or null (e.g. a removed/unloaded rest point). */
	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	AActor* FindProgressActor(FGuid Id) const;

	uint64 GetSnapshotGeneration() const { return SnapshotGeneration; }
	FTerWorldProgressSnapshotReady OnSnapshotReady;
	bool RegisterProgressComponent(UTerWorldProgressComponent* Component);
	void UnregisterProgressComponent(UTerWorldProgressComponent* Component);

	/** Retained native snapshot-export API; the registered participant is the global subsystem. */
	bool CaptureSaveData(FString& OutDataJson, FString& OutError) const;

private:
	friend class ATerEnemySpawner;

	int32 GetDropCount(FGuid SpawnerId, const FPrimaryAssetId& ItemId) const;
	uint64 GetDropSnapshotGeneration() const;
	void RecordDrop(FGuid SpawnerId, const FPrimaryAssetId& ItemId, uint64 DropSnapshotGeneration);

	UTerGlobalWorldProgressSubsystem* GetGlobalProgress() const;
	bool EnsureGlobalConnection();
	void HandleGlobalSnapshotReady(bool bNewSnapshot);
	void HandleGlobalChange(ETerWorldProgressChange Change, const FString& MapPackage, const FTerWorldProgressKey& Key);
	void BroadcastChange(ETerWorldProgressChange Change, const FTerWorldProgressKey& Key = {});
	bool CanChangeProgress() const;

	TWeakObjectPtr<UTerGlobalWorldProgressSubsystem> GlobalProgress;
	FDelegateHandle SnapshotHandle;
	FDelegateHandle ChangeHandle;
	TMultiMap<FGuid, TWeakObjectPtr<UTerWorldProgressComponent>> Participants;
	mutable FString CurrentMapPackage;
	uint64 SnapshotGeneration = 0;
	bool bRuntimeStarted = false;
	bool bIgnoreCompletedProgress = false;
};
