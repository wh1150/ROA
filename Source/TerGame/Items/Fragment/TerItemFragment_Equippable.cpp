// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_Equippable.h"

#include "Items/TerItemTags.h"

#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemRowData.h"
#include "Items/Equipment/TerEquipmentValidation.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_Equippable)

#define LOCTEXT_NAMESPACE "TerItemFragment_Equippable"

const FTerEquipmentRow* UTerItemFragment_Equippable::ResolveRow(
	const UTerItemDefinition& Definition, FString& OutError) const
{
	OutError.Reset();
	FDataTableRowHandle Handle;
	Handle.DataTable = EquipmentTable;
	Handle.RowName = Definition.GetRowName();
	TArray<FString> Errors;
	const auto* Row = TerEquipmentValidation::CollectRowDeferred<FTerEquipmentRow>(Handle, [&]()
	{
		return TerEquipmentValidation::Path(&Definition, TEXT("Equippable.EquipmentTable"), Handle.DataTable, Handle.RowName);
	}, Errors);
	if (!Errors.IsEmpty())
	{
		OutError = Errors[0];
	}
	return Row;
}

FGameplayTag UTerItemFragment_Equippable::GetSlotType(const UTerItemDefinition& Definition) const
{
	FString Error;
	const auto* Row = ResolveRow(Definition, Error);
	return Row ? Row->SlotType : FGameplayTag();
}

bool UTerItemFragment_Equippable::GetPowerCost(const UTerItemDefinition& Definition, float& OutCost, FString& OutError) const
{
	OutCost = 0.0f;
	const auto* Row = ResolveRow(Definition, OutError);
	if (!Row)
	{
		return false;
	}
	OutCost = Row->PowerCost;
	return true;
}

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_Equippable::ValidateFragment(
	const UTerItemDefinition& Definition, FDataValidationContext& Context) const
{
	using namespace TerEquipmentValidation;
	TArray<FString> Errors;
	FString Error;
	const auto* Row = ResolveRow(Definition, Error);
	if (!Row)
	{
		Errors.Add(Error);
	}
	if (Row)
	{
		if (!FTerEquipmentSlot::IsValidSlotType(Row->SlotType))
		{
			Errors.Add(Message(Path(&Definition, TEXT("Equippable.EquipmentTable.SlotType"), EquipmentTable, Definition.GetRowName()),
				TEXT("슬롯 종류가 유효하지 않음"), Row->SlotType.ToString(), TEXT("Ter.Item.Equipment.Slot child")));
		}
		if (!FMath::IsFinite(Row->PowerCost))
		{
			Errors.Add(Message(Path(&Definition, TEXT("Equippable.EquipmentTable.PowerCost"), EquipmentTable, Definition.GetRowName()),
				TEXT("비용이 유한하지 않음"), LexToString(Row->PowerCost), TEXT("finite")));
		}
		if (Row->PowerCost < 0.0f)
		{
			Errors.Add(Message(Path(&Definition, TEXT("Equippable.EquipmentTable.PowerCost"), EquipmentTable, Definition.GetRowName()),
				TEXT("비용이 음수임"), LexToString(Row->PowerCost), TEXT(">= 0")));
		}
	}
	return Report(Context, Errors);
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
	const auto* Definition = Instance.GetDefinition();
	const FGameplayTag SlotType = Definition ? GetSlotType(*Definition) : FGameplayTag();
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
	if (!Definition || !GetPowerCost(*Definition, PowerCost, Error) || PowerCost == 0.0f)
	{
		return;
	}
	auto& PowerHeader = OutRows.AddDefaulted_GetRef();
	PowerHeader.KeyTag = TerItemTags::Info_Section;
	PowerHeader.bUseDescription = true;
	PowerHeader.Description = NSLOCTEXT("TerItemInfo", "EquipmentSection", "[장비 정보]");
	auto& Power = OutRows.AddDefaulted_GetRef();
	Power.KeyTag = TerItemTags::Info_PowerCost;
	Power.Label = NSLOCTEXT("TerItemInfo", "PowerCost", "소모 전력");
	Power.Value = FText::AsNumber(PowerCost);
}
