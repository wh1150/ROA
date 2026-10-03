// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_Equippable.h"

#include "Items/Fragment/TerItemFragment_WeaponPresentation.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemTags.h"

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
	EDataValidationResult Result = EDataValidationResult::Valid;
	if (EquipmentSlot == ETerEquipmentSlot::None)
	{
		Context.AddError(LOCTEXT("MissingEquipmentSlot", "Equippable Fragment EquipmentSlot must be valid."));
		Result = EDataValidationResult::Invalid;
	}

	if (EquipmentDefinition.IsNull())
	{
		Context.AddError(LOCTEXT("MissingEquipmentDefinition", "Equippable Fragment must reference an EquipmentDefinition."));
		Result = EDataValidationResult::Invalid;
	}

	if ((OwnerDefinition.ItemCategory == TerItemTags::Category_Equipment_Katana && EquipmentSlot != ETerEquipmentSlot::Katana) ||
		(OwnerDefinition.ItemCategory == TerItemTags::Category_Equipment_GreatSword && EquipmentSlot != ETerEquipmentSlot::GreatSword) ||
		(EquipmentSlot == ETerEquipmentSlot::Katana && OwnerDefinition.ItemCategory != TerItemTags::Category_Equipment_Katana) ||
		(EquipmentSlot == ETerEquipmentSlot::GreatSword && OwnerDefinition.ItemCategory != TerItemTags::Category_Equipment_GreatSword))
	{
		Context.AddError(LOCTEXT("MismatchedItemCategory", "Equippable Fragment EquipmentSlot must match the item's Katana or GreatSword category."));
		Result = EDataValidationResult::Invalid;
	}

	if ((EquipmentSlot == ETerEquipmentSlot::Katana || EquipmentSlot == ETerEquipmentSlot::GreatSword) &&
		!OwnerDefinition.FindFragment<UTerItemFragment_WeaponPresentation>())
	{
		Context.AddError(LOCTEXT("MissingWeaponPresentation", "Katana and GreatSword items require a WeaponPresentation Fragment."));
		Result = EDataValidationResult::Invalid;
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
