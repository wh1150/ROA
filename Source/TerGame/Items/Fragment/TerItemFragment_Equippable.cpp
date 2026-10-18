// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_Equippable.h"

#include "Items/TerItemDefinition.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_Equippable)

#define LOCTEXT_NAMESPACE "TerItemFragment_Equippable"

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_Equippable::ValidateFragment(
	const UTerItemDefinition& OwnerDefinition,
	FDataValidationContext& Context) const
{
	if (!FTerEquipmentSlot::IsValidSlotType(SlotType))
	{
		Context.AddError(LOCTEXT("InvalidSlotType", "Equippable SlotType must be a child of Ter.Equipment.Slot."));
		return EDataValidationResult::Invalid;
	}
	return EDataValidationResult::Valid;
}
#endif

#undef LOCTEXT_NAMESPACE
