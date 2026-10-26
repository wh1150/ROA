// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_Equippable.h"

#include "Items/TerItemTags.h"

#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemRowData.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_Equippable)

#define LOCTEXT_NAMESPACE "TerItemFragment_Equippable"

bool UTerItemFragment_Equippable::GetPowerCost(const UTerItemDefinition& Definition, float& OutCost, FString& OutError) const
{
	OutCost = 0.0f;
	if (!EquipmentTable) return true;
	if (EquipmentTable->GetRowStruct() != FTerEquipmentRow::StaticStruct() || Definition.GetRowName().IsNone())
	{
		OutError = TEXT("Equippable requires an EquipmentTable of FTerEquipmentRow and a common RowName.");
		return false;
	}
	const FTerEquipmentRow* Row = EquipmentTable->FindRow<FTerEquipmentRow>(Definition.GetRowName(), TEXT("Equippable"), false);
	if (!Row)
	{
		OutError = FString::Printf(TEXT("Equipment row '%s' is missing in '%s'."), *Definition.GetRowName().ToString(), *EquipmentTable->GetName());
		return false;
	}
	if (!FMath::IsFinite(Row->PowerCost) || Row->PowerCost < 0.0f)
	{
		OutError = TEXT("Equipment PowerCost must be finite and nonnegative.");
		return false;
	}

	OutCost = Row->PowerCost;
	return true;
}

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_Equippable::ValidateFragment(
	const UTerItemDefinition& OwnerDefinition,
	FDataValidationContext& Context) const
{
	if (!FTerEquipmentSlot::IsValidSlotType(SlotType))
	{
		Context.AddError(LOCTEXT("InvalidSlotType", "Equippable SlotType must be a child of Ter.Item.Equipment.Slot."));
		return EDataValidationResult::Invalid;
	}
	FString Error;
	float PowerCost;
	if (!GetPowerCost(OwnerDefinition, PowerCost, Error))
	{
		Context.AddError(FText::FromString(Error));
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
	Header.KeyTag = TerItemTags::Info_Section;
	Header.bUseDescription = true;
	Header.Description = NSLOCTEXT("TerItemInfo", "SlotSection", "[장착 부위]");
	FTerItemInfoRow& Row = OutRows.AddDefaulted_GetRef();
	Row.KeyTag = TerItemTags::Info_SlotType;
	Row.Label = NSLOCTEXT("TerItemInfo", "SlotType", "슬롯 종류");
	Row.Value = Context.GetSlotDisplayName(SlotType);
	FString Error;
	float PowerCost;
	const auto* Definition = Instance.GetDefinition();
	if (!Definition || !GetPowerCost(*Definition, PowerCost, Error)) return;
	auto& PowerHeader = OutRows.AddDefaulted_GetRef();
	PowerHeader.KeyTag = TerItemTags::Info_Section;
	PowerHeader.bUseDescription = true;
	PowerHeader.Description = NSLOCTEXT("TerItemInfo", "EquipmentSection", "[장비 정보]");
	auto& Power = OutRows.AddDefaulted_GetRef();
	Power.KeyTag = TerItemTags::Info_PowerCost;
	Power.Label = NSLOCTEXT("TerItemInfo", "PowerCost", "소모 전력");
	Power.Value = FText::AsNumber(PowerCost);
}
