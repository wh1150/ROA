#pragma once

#include "Items/Fragment/TerItemFragment_Usable.h"
#include "Items/TerItemChargeTypes.h"
#include "TerItemFragment_Rechargeable.generated.h"

class UAnimMontage;
class UTerConsumableEffectRegistry;
class UTerInventoryManagerComponent;
struct FTerResolvedConsumableEffect;

/** Static charge rules; the ItemInstance owns the persistent charge state. */
UCLASS()
class TERGAME_API UTerItemFragment_Rechargeable : public UTerItemFragment_Usable
{
	GENERATED_BODY()

public:
	virtual void GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows, const FTerItemInfoContext& Context = FTerItemInfoContext()) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Charge", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerItemChargeStageRow"))
	TObjectPtr<UDataTable> StageTable;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Charge", meta=(ClampMin="0", UIMin="0"))
	int32 InitialUpgradeLevel = 0;

	virtual void GetInitialRuntimeState(TArray<TInstancedStruct<FTerItemRuntimeState>>& OutStates) const override;
	virtual void OnInstanceCreated(UTerItemInstance& Instance) const override;

	bool GetStageData(int32 UpgradeLevel, FTerItemChargeStageRow& OutStage, FString& OutError) const;
	bool GetCurrentStage(const UTerItemInstance& Instance, FTerItemChargeStageRow& OutStage, FString& OutError) const;

	/** 현재 단계의 최대 횟수에 소유 플레이어의 포션 최대 횟수 보너스를 더한 값이다. 단계 데이터가 잘못되면 0을 반환한다. */
	int32 GetMaxCharges(const UTerItemInstance& Instance) const;

	/** 플레이어의 최대 횟수 보너스가 Delta만큼 바뀐 뒤 호출한다. 늘면 현재 횟수도 같이 늘리고, 줄면 새 최대치로 자른다. */
	bool ApplyMaxChargesBonusChange(UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance, int32 Delta) const;
	virtual bool ResolveUse(const UTerItemInstance& Instance, TArray<FTerResolvedConsumableEffect>& OutEffects, FString& OutError) const override;
	virtual bool CanUse(const UTerItemInstance& Instance, FString& OutError) const override;
	virtual bool PayUseCost(UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance) const override;

	/** Named mutations enforce authority, inventory ownership and the Fragment's state/table rules. */
	bool ConsumeCharge(UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance) const;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Charge")
	bool RefillCharges(UTerInventoryManagerComponent* Inventory, UTerItemInstance* Instance) const;

	/** Advances exactly one stage and preserves current charges; rejects the final stage. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Charge")
	bool Upgrade(UTerInventoryManagerComponent* Inventory, UTerItemInstance* Instance) const;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif

private:
	bool CanUse(const UTerItemInstance& Instance, FTerItemChargeStageRow& OutStage, FString& OutError) const;
	static int32 GetMaxCharges(const UTerItemInstance& Instance, const FTerItemChargeStageRow& Stage);
	/** 현재 단계의 회복량에 소유 플레이어의 포션 회복량 보너스를 더한 값이다. */
	static float GetHealAmount(const UTerItemInstance& Instance, const FTerItemChargeStageRow& Stage);
	bool ConsumeValidatedCharge(UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance) const;
	bool ValidateStages(FString& OutError) const;
	bool CanMutate(const UTerInventoryManagerComponent& Inventory, const UTerItemInstance& Instance) const;
	void BroadcastChange(UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance, const FTerItemChargeState& PreviousState) const;
};
