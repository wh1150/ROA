#include "Items/Fragment/TerItemFragment_BurstSlotUpgradeModule.h"

#if WITH_EDITOR
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Misc/DataValidation.h"
#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_BurstSlotUpgradeModule)

#if WITH_EDITOR

EDataValidationResult UTerItemFragment_BurstSlotUpgradeModule::ValidateFragment(
	const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const
{
	EDataValidationResult Result = EDataValidationResult::Valid;
	if (!Module)
	{
		Context.AddError(FText::FromString(TEXT("BurstSlotUpgradeModule requires a Module.")));
		Result = EDataValidationResult::Invalid;
	}
	const auto* Equippable = OwnerDefinition.FindFragment<UTerItemFragment_Equippable>();
	if (!Equippable || TerEquipmentSlots::GetBurstNumber(Equippable->SlotType) == 0)
	{
		Context.AddError(FText::FromString(TEXT("BurstSlotUpgradeModule requires a numbered BurstModule Equippable type (Ter.Equipment.Slot.BurstModule.1~4).")));
		Result = EDataValidationResult::Invalid;
	}
	return Result;
}
#endif
