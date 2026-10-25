#pragma once

#include "Items/TerItemFragment.h"
#include "TerItemFragment_BurstSlotUpgradeModule.generated.h"

class UTerBurstSlotUpgradeModuleData;

/** 장착된 번호 BurstModule 슬롯의 버스트 하나에 Burst Slot Upgrade Module(협공 등)을 적용합니다. */
UCLASS()
class TERGAME_API UTerItemFragment_BurstSlotUpgradeModule : public UTerItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Burst")
	TObjectPtr<UTerBurstSlotUpgradeModuleData> Module;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
