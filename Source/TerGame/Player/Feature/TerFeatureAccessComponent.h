#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Save/TerSaveSectionParticipant.h"
#include "TerFeatureAccessComponent.generated.h"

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

	FGameplayTagContainer LockedFeatures;
	TOptional<FTerFeatureAccessSaveData> PreparedSaveData;
};
