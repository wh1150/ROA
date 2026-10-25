// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_Equippable.h"

#include "Items/TerItemTags.h"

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

void UTerItemFragment_Equippable::GetProvidedActions(FGameplayTagContainer& OutActions) const
{
	Super::GetProvidedActions(OutActions);
	OutActions.AddTag(TerItemTags::Action_UI_Equip);
	OutActions.AddTag(TerItemTags::Action_UI_Unequip);
}

void UTerItemFragment_Equippable::GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows, const FTerItemInfoContext& Context) const
{
	FTerItemInfoRow& Header = OutRows.AddDefaulted_GetRef();
	Header.KeyTag = TerItemTags::Info_SlotType;
	Header.bUseDescription = true;
	Header.Description = NSLOCTEXT("TerItemInfo", "SlotSection", "[장착 부위]");
	FTerItemInfoRow& Row = OutRows.AddDefaulted_GetRef();
	Row.KeyTag = TerItemTags::Info_SlotType;
	Row.Label = NSLOCTEXT("TerItemInfo", "SlotType", "Slot type");
	Row.Value = Context.GetSlotDisplayName(SlotType);
}
