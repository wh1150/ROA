#pragma once

#include "Components/ActorComponent.h"
#include "Player/TerPopupObjectiveMessages.h"
#include "Save/TerSaveSectionParticipant.h"
#include "TerObjectiveTrackerComponent.generated.h"

class APlayerState;
class APawn;
class UAbilitySystemComponent;
class UDataTable;
struct FStreamableHandle;
struct FTerWorldResetMessage;

USTRUCT()
struct FTerTrackedObjective
{
	GENERATED_BODY()

	UPROPERTY()
	FTerObjectiveChangedMessage Snapshot;

	UPROPERTY()
	TMap<FName, TObjectPtr<UTerObjectiveSignalObserver>> Observers;
};

DECLARE_MULTICAST_DELEGATE(FTerObjectivesChanged);

/** Player-owned state, independent of the host that issued a main objective. Never ticks. */
UCLASS(ClassGroup=(Ter))
class TERGAME_API UTerObjectiveTrackerComponent : public UActorComponent, public ITerSaveSectionParticipant
{
	GENERATED_BODY()

public:
	UTerObjectiveTrackerComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	static UTerObjectiveTrackerComponent* Find(const APlayerController* Player);
	bool IsTableLoading() const;
	bool Issue(FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId, FString& OutError);
	bool SatisfySubObjective(FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId, FName Key, FString& OutError);
	bool CompleteObjective(FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId, FGuid& OutInstance, FString& OutError);
	bool QuerySatisfied(FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId, FName Key, bool& bOutSatisfied, FString& OutError) const;
	bool GetSnapshot(FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId, FTerObjectiveChangedMessage& OutSnapshot) const;
	bool GetState(FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId, ETerObjectiveState& OutState) const;
	void ClearEventSession(FGuid SessionId);

	/** Returns completed instances in the same group only when every visible member is completed. */
	TArray<FGuid> BeginCompletionPresentation(FGuid InstanceId, float HoldSeconds, float FadeSeconds);
	void PublishCompletionPresentation(const TArray<FGuid>& InstanceIds);
	void EndCompletionPresentation(const TArray<FGuid>& InstanceIds);
	FTerObjectivesChanged OnChanged;

	virtual FName GetSaveCategory() const override;
	virtual FName GetSaveSectionName() const override;
	virtual int32 GetSaveSectionVersion() const override;
	virtual bool CaptureSaveData(FString& OutDataJson, FString& OutError) const override;
	virtual bool MigrateSaveData(int32 FromVersion, FString& InOutDataJson, FString& OutError) override;
	virtual bool CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
		const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const override;
	virtual bool PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError) override;
	virtual bool ValidatePreparedSaveData(FString& OutError) const override;
	virtual void ApplyPreparedSaveData() override;
	virtual void DiscardPreparedSaveData() override;

private:
	APlayerController* GetPlayer() const;
	const FTerObjectiveRow* FindRow(FName ObjectiveId) const;
	FGuid FindInstance(FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId) const;
	FTerTrackedObjective MakeEntry(FName ObjectiveId, ETerObjectiveLayer Layer, FGuid SessionId, const FTerObjectiveRow& Row) const;
	void HandleTableLoaded();
	void RebindObservers();
	void StopObservers();
	void StopSatisfiedObservers();
	void CountSignal(FGuid InstanceId, FName Key);
	void UpdateState(FTerTrackedObjective& Entry);
	void RemoveEntry(FGuid InstanceId);
	void Publish(FTerObjectiveChangedMessage Snapshot);
	void PopulateMarkers(FTerObjectiveChangedMessage& Snapshot) const;
	void HandleTargetsChanged();
	void HandleSnapshotRequest(FGameplayTag Channel, const FTerObjectiveRequestMessage& Request);
	void HandleReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void HandleDeath(FGameplayTag Tag, int32 Count);
	void ClearEvents();
	void HandleSectionsApplied();

	UFUNCTION()
	void HandlePawnSet(APlayerState* Player, APawn* NewPawn, APawn* OldPawn);

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> ObjectiveTable;

	UPROPERTY(Transient)
	TMap<FGuid, FTerTrackedObjective> Entries;

	UPROPERTY(Transient)
	TSet<FName> CompletedMain;

	UPROPERTY(Transient)
	TArray<FTerTrackedObjective> PreparedEntries;

	UPROPERTY(Transient)
	TArray<FName> PreparedCompleted;

	TSharedPtr<FStreamableHandle> TableLoad;
	TWeakObjectPtr<UAbilitySystemComponent> DeathASC;
	FDelegateHandle DeathHandle;
	FDelegateHandle SectionsAppliedHandle;
	FDelegateHandle TargetsChangedHandle;
	FGameplayMessageListenerHandle SnapshotListener;
	FGameplayMessageListenerHandle ResetListener;
	bool bHasPreparedData = false;
	bool bEndingPlay = false;
};
