#pragma once

#include "Player/Abilities/TerGameplayAbility_UseItem.h"
#include "TerGameplayAbility_UseRechargeableItem.generated.h"

/** Shares use animation/event flow; pays one charge instead of removing inventory items. */
UCLASS()
class TERGAME_API UTerGameplayAbility_UseRechargeableItem : public UTerGameplayAbility_UseItem
{
	GENERATED_BODY()

protected:
	virtual bool CanHandleItem(const UTerItemInstance& ItemInstance) const override;
	virtual bool ResolveItemUse(const UTerItemInstance& ItemInstance, TArray<FTerResolvedConsumableEffect>& OutEffects,
		UAnimMontage*& OutMontage, FString& OutError) const override;
	virtual bool PayItemUseCost(UTerInventoryManagerComponent& Inventory, UTerItemInstance& ItemInstance) const override;
};
