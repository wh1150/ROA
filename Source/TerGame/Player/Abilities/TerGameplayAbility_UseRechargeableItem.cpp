#include "Player/Abilities/TerGameplayAbility_UseRechargeableItem.h"

#include "Items/Fragment/TerItemFragment_Consumable.h"
#include "Items/Fragment/TerItemFragment_Rechargeable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_UseRechargeableItem)

bool UTerGameplayAbility_UseRechargeableItem::CanHandleItem(const UTerItemInstance& ItemInstance) const
{
	const UTerItemDefinition* Definition = ItemInstance.GetDefinition();
	return Definition && Definition->FindFragment<UTerItemFragment_Rechargeable>();
}

bool UTerGameplayAbility_UseRechargeableItem::ResolveItemUse(const UTerItemInstance& ItemInstance,
	TArray<FTerResolvedConsumableEffect>& OutEffects, UAnimMontage*& OutMontage, FString& OutError) const
{
	const UTerItemDefinition* Definition = ItemInstance.GetDefinition();
	const UTerItemFragment_Rechargeable* Rechargeable = Definition ? Definition->FindFragment<UTerItemFragment_Rechargeable>() : nullptr;
	OutMontage = Rechargeable ? Rechargeable->UseMontage.Get() : nullptr;
	if (!Rechargeable || ItemInstance.GetStackCount() != 1)
	{
		OutError = TEXT("Rechargeable item requires a charge Fragment and a single-item stack.");
		return false;
	}
	return Rechargeable->ResolveUse(ItemInstance, OutEffects, OutError);
}

bool UTerGameplayAbility_UseRechargeableItem::PayItemUseCost(UTerInventoryManagerComponent& Inventory, UTerItemInstance& ItemInstance) const
{
	const UTerItemDefinition* Definition = ItemInstance.GetDefinition();
	const UTerItemFragment_Rechargeable* Rechargeable = Definition ? Definition->FindFragment<UTerItemFragment_Rechargeable>() : nullptr;
	return Rechargeable && Rechargeable->ConsumeCharge(Inventory, ItemInstance);
}
