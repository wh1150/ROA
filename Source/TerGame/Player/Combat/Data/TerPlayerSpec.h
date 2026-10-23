#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TerAttackTypes.h"
#include "TerPlayerSpec.generated.h"

class UTerAttackMotionData;
class UTerAttackMotionPreset;
class UTerBurstSlotUpgradeModuleData;

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerSpec
{
	GENERATED_BODY()

public:
	const UTerAttackMotionPreset* GetDefaultAttackPreset() const { return DefaultAttackPreset; }

	UTerAttackMotionPreset* GetCurrentAttackPreset() const { return CurrentAttackPreset; }

	UTerAttackMotionData* GetAttackData(FGameplayTag AttackTag) const;

	void SetAttackPresetForSlot(FTerEquipmentSlot EquipmentSlot, const UTerAttackMotionPreset* Preset, UObject* Outer);

	void ClearAttackPresetForSlot(FTerEquipmentSlot EquipmentSlot, UObject* Outer);

	void ResetCurrentAttackPreset(UObject* Outer);

	bool TryEquipBurstSlotUpgradeModule(FGameplayTag AttackTag,
		UTerBurstSlotUpgradeModuleData* Module, FString& OutError);

	UTerBurstSlotUpgradeModuleData* GetEquippedBurstSlotUpgradeModule(FGameplayTag AttackTag) const;

	/** Returns whether a module was equipped on that Burst slot. */
	bool UnequipBurstSlotUpgradeModule(FGameplayTag AttackTag);

	const TMap<FGameplayTag, TObjectPtr<UTerBurstSlotUpgradeModuleData>>& GetEquippedBurstSlotUpgradeModules() const { return BurstSlotUpgradeModules; }

private:
	UPROPERTY(EditDefaultsOnly, Category="Attack")
	TObjectPtr<UTerAttackMotionPreset> DefaultAttackPreset;

	UPROPERTY(Transient, VisibleAnywhere, Category="Attack")
	TObjectPtr<UTerAttackMotionPreset> CurrentAttackPreset;

	UPROPERTY(Transient)
	TMap<FTerEquipmentSlot, TObjectPtr<const UTerAttackMotionPreset>> AttackPresetsBySlot;

	UPROPERTY(Transient, VisibleAnywhere, Category="Attack|Burst Slot Upgrade Module")
	TMap<FGameplayTag, TObjectPtr<UTerBurstSlotUpgradeModuleData>> BurstSlotUpgradeModules;

	void RebuildCurrentAttackPreset(UObject* Outer);
};
