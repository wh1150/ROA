#pragma once

#include "Components/ActorComponent.h"
#include "Save/TerSaveSectionParticipant.h"
#include "World/Objective/TerObjectiveTypes.h"
#include "TerObjectiveTrackerComponent.generated.h"

class UAbilitySystemComponent;
struct FGameplayEventData;
struct FStreamableHandle;

DECLARE_MULTICAST_DELEGATE(FTerObjectivesChanged);
DECLARE_MULTICAST_DELEGATE_OneParam(FTerObjectiveCompleted, FName);

/** Authoritative player progress. Static data loads independently of save readiness. */
UCLASS(ClassGroup=(Ter))
class TERGAME_API UTerObjectiveTrackerComponent : public UActorComponent, public ITerSaveSectionParticipant
{
	GENERATED_BODY()

public:
	UTerObjectiveTrackerComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	bool Issue(FName Id, bool bResetProgress);
	void SetObjectiveTable(UDataTable* Table);
	bool Complete(FName Id);
	bool Reset(FName Id);
	bool IsCompleted(FName Id) const;
	const TArray<FTerObjectiveProgress>& GetActiveObjectives() const;
	const TSet<FName>& GetCompletedObjectives() const;
	const FTerObjectiveRow* FindRow(FName Id) const;

	FTerObjectivesChanged OnObjectivesChanged;
	FTerObjectiveCompleted OnObjectiveCompleted;

	virtual FName GetSaveCategory() const override;
	virtual FName GetSaveSectionName() const override;
	virtual int32 GetSaveSectionVersion() const override;
	virtual bool CaptureSaveData(FString& OutDataJson, FString& OutError) const override;
	virtual bool CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
		const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const override;
	virtual bool PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError) override;
	virtual bool ValidatePreparedSaveData(FString& OutError) const override;
	virtual void ApplyPreparedSaveData() override;
	virtual void DiscardPreparedSaveData() override;

private:
	void HandlePlayerEvent(FGameplayTag EventTag, const FGameplayEventData* Payload);
	void ReconcileTable();
	void NotifyChanges(const TArray<FName>& NewlyCompleted);

	UPROPERTY(Transient)
	TArray<FTerObjectiveProgress> Active;

	UPROPERTY(Transient)
	TSet<FName> Completed;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> ObjectiveTable;

	UPROPERTY(Transient)
	FTerObjectiveSaveData PreparedSaveData;

	TWeakObjectPtr<UAbilitySystemComponent> PlayerASC;
	TSharedPtr<FStreamableHandle> TableLoadHandle;
	FDelegateHandle PlayerEventHandle;
	bool bHasPreparedSaveData = false;
};
