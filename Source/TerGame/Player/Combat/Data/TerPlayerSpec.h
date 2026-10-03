#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TerAttackTypes.h"
#include "TerPlayerSpec.generated.h"

class UTerAttackMotionData;
class UTerAttackMotionPreset;

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerSpec
{
	GENERATED_BODY()

public:
	const UTerAttackMotionPreset* GetDefaultAttackPreset() const { return DefaultAttackPreset; }

	UTerAttackMotionPreset* GetCurrentAttackPreset() const { return CurrentAttackPreset; }

	UTerAttackMotionData* GetAttackData(FGameplayTag AttackTag) const;

	void SetAttackPresetForSlot(ETerEquipmentSlot EquipmentSlot, const UTerAttackMotionPreset* Preset, UObject* Outer);

	void ClearAttackPresetForSlot(ETerEquipmentSlot EquipmentSlot, UObject* Outer);

	void ResetCurrentAttackPreset(UObject* Outer);

private:
	UPROPERTY(EditDefaultsOnly, Category="Attack")
	TObjectPtr<UTerAttackMotionPreset> DefaultAttackPreset;

	UPROPERTY(Transient, VisibleAnywhere, Category="Attack")
	TObjectPtr<UTerAttackMotionPreset> CurrentAttackPreset;

	UPROPERTY(Transient)
	TMap<ETerEquipmentSlot, TObjectPtr<const UTerAttackMotionPreset>> AttackPresetsBySlot;

	void RebuildCurrentAttackPreset(UObject* Outer);
};
