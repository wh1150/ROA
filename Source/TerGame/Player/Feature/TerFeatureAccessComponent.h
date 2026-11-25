#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Save/TerSaveSectionParticipant.h"
#include "Player/Feature/TerUIGuideTypes.h"
#include "TerFeatureAccessComponent.generated.h"

class ATerPlayerController;
class IInputProcessor;
class UDataTable;
class UTerUIActivatableWidget;

DECLARE_DELEGATE_OneParam(FTerUIGuideFinished, bool);

class ATerPlayerState;

USTRUCT()
struct FTerFeatureAccessChangedMessage
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<ATerPlayerState> PlayerState = nullptr;
};

USTRUCT()
struct FTerFeatureAccessSaveData
{
	GENERATED_BODY()

	UPROPERTY()
	FGameplayTagContainer LockedFeatures;
};

UCLASS(BlueprintType)
class TERGAME_API UTerFeatureAccessComponent : public UActorComponent, public ITerSaveSectionParticipant
{
	GENERATED_BODY()

public:
	UTerFeatureAccessComponent();

	void LockFeatures(const FGameplayTagContainer& Features);
	void UnlockFeatures(const FGameplayTagContainer& Features);
	bool IsFeatureLocked(FGameplayTag Feature) const;

	bool StartGuide(FGuid OwnerId, FName GuideId, FTerUIGuideFinished OnFinished);
	void CancelGuide(FGuid OwnerId);
	bool IsGuideActive() const;
	UFUNCTION(BlueprintPure, Category="UI Guide")
	bool IsUIActionAllowed(FGameplayTag Action, FName TargetId) const;
	UFUNCTION(BlueprintPure, Category="UI Guide")
	bool IsUIActionHighlighted(FGameplayTag Action, FName TargetId) const;
	bool CanCloseScreen() const;
	void NotifyUIActionPerformed(FGameplayTag Action, FName TargetId);
	const FTerUIGuideStep* GetCurrentGuideStep() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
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

	void SetLockedFeatures(FGameplayTagContainer NewLockedFeatures);
	void BroadcastGuideChanged(FName GuideId, int32 StepIndex, bool bEnded) const;
	void FinishGuide(bool bCancelled, bool bNotifyFinished = true);

	UPROPERTY(EditDefaultsOnly, Category="UI Guide", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerUIGuideRow"))
	TObjectPtr<UDataTable> GuideTable;

	FGuid GuideOwnerId;
	FGuid GuideRunId;
	FName ActiveGuideId;
	UPROPERTY(Transient)
	FTerUIGuideRow ActiveGuideRow;
	int32 GuideStepIndex = INDEX_NONE;
	TWeakObjectPtr<ATerPlayerController> GuideController;
	TWeakObjectPtr<UTerUIActivatableWidget> GuideTextWidget;
	TSharedPtr<IInputProcessor> GuideInputProcessor;
	FTerUIGuideFinished GuideFinished;
	bool bGuideEndingPlay = false;

	FGameplayTagContainer LockedFeatures;
	TOptional<FTerFeatureAccessSaveData> PreparedSaveData;
};
