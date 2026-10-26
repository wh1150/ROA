#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/Equipment/TerEquipmentSetDefinition.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemRowData.h"
#include "Items/TerItemTags.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "TerLogChannels.h"
#include "Misc/DataValidation.h"

bool UTerItemFragment_EquipmentEffects::GetEffectSource(const UTerItemDefinition& Definition,
	FTerEquipmentEffectSource& OutSource, FString& Error) const
{
	OutSource = FTerEquipmentEffectSource();
	FTerEquipmentEffectSource Source;
	Source.ItemRowName = Definition.GetRowName();
	Source.EffectRegistry = EffectRegistry;
	Source.PassiveAbilities = PassiveAbilities;
	for (const auto& Entry : Effects)
	{
		const auto* Row = ResolveEffectRow(Entry, Definition, Error);
		if (!Row) return false;
		Source.Effects.Add(FTerEquipmentEffectDefinition::FromRow(Entry, *Row));
	}
	OutSource = MoveTemp(Source);
	return true;
}

bool UTerItemFragment_EquipmentEffects::ValidateSetMembership(const UTerItemDefinition& Definition, FString& Error) const
{
	const auto* Equippable = Definition.FindFragment<UTerItemFragment_Equippable>();
	if (SetDefinition && Equippable && Equippable->SlotType.MatchesTag(TerEquipmentSlotTags::BurstModule))
	{
		Error = TEXT("BurstModule equipment cannot reference a SetDefinition or participate in a set.");
		return false;
	}
	return !SetDefinition || SetDefinition->ValidateDefinition(Error);
}

const FTerEquipmentEffectRow* UTerItemFragment_EquipmentEffects::ResolveEffectRow(
	const FTerEquipmentEffectEntry& Entry, const UTerItemDefinition& Definition, FString& Error) const
{
	if (!Entry.MagnitudeRow.DataTable ||
		Entry.MagnitudeRow.DataTable->GetRowStruct() != FTerEquipmentEffectRow::StaticStruct() ||
		Entry.MagnitudeRow.RowName.IsNone())
	{
		Error = FString::Printf(TEXT("%s: select a row from a FTerEquipmentEffectRow table."), *GetPathName());
		return nullptr;
	}
	const auto* Row = Entry.MagnitudeRow.GetRow<FTerEquipmentEffectRow>(TEXT("EquipmentEffects"));
	if (!Row || Definition.GetRowName().IsNone() || Row->ItemRowName != Definition.GetRowName())
	{
		Error = FString::Printf(TEXT("%s row '%s': expected ItemRowName '%s'."),
			*GetPathNameSafe(Entry.MagnitudeRow.DataTable), *Entry.MagnitudeRow.RowName.ToString(),
			*Definition.GetRowName().ToString());
		return nullptr;
	}
	return Row;
}

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_EquipmentEffects::ValidateFragment(
	const UTerItemDefinition& Definition, FDataValidationContext& Context) const
{
	FString Error;
	FTerEquipmentEffectSource Source;
	EDataValidationResult Result = EDataValidationResult::Invalid;
	if (GetEffectSource(Definition, Source, Error)) Result = Source.ValidateData(Context);
	else Context.AddError(FText::FromString(Error));
	if (!Definition.FindFragment<UTerItemFragment_Equippable>() || !
		ValidateSetMembership(Definition, Error))
	{
		Context.AddError(FText::FromString(Error.IsEmpty() ? TEXT("EquipmentEffects requires Equippable.") : Error));
		Result = EDataValidationResult::Invalid;
	}
	const auto* Equippable = Definition.FindFragment<UTerItemFragment_Equippable>();
	for (const auto& Entry : Effects)
	{
		if (Entry.bMatchEquippedBurstNumber && (!Equippable ||
			(TerEquipmentSlots::GetBurstNumber(Equippable->SlotType) == 0 &&
			 Equippable->SlotType != TerEquipmentSlotTags::BurstModule_Common)))
		{
			Context.AddWarning(FText::FromString(TEXT(
				"MatchEquippedBurstNumber requires a numbered or Common BurstModule slot; this effect will never match.")));
		}
		if (Entry.bMatchEquippedBurstNumber && !Entry.EventTag.MatchesTag(TerPlayerEventTags::Burst))
		{
			Context.AddWarning(FText::FromString(TEXT(
				"MatchEquippedBurstNumber only matches Ter.Player.Event.Burst events; this effect will never match.")));
		}
	}
	return Result;
}
#endif
void UTerItemFragment_EquipmentEffects::GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows,
                                                    const FTerItemInfoContext& Context) const
{
	FString Error;
	const UTerItemDefinition* Definition = Instance.GetDefinition();
	if (!Definition) return;
	FTerEquipmentEffectSource Source;
	if (GetEffectSource(*Definition, Source, Error))
	{
		TArray<FTerItemInfoRow> EffectRows;
		Source.GetInfoRows(EffectRows);
		if (!EffectRows.IsEmpty())
		{
			auto& EffectsHeader = OutRows.AddDefaulted_GetRef();
			EffectsHeader.KeyTag = TerItemTags::Info_Section;
			EffectsHeader.bUseDescription = true;
			EffectsHeader.Description = NSLOCTEXT("TerItemInfo", "EquipmentEffectsSection", "[장비 개별 효과]");
			for (int32 Index = 0; Index < EffectRows.Num(); ++Index)
			{
				auto& Row = EffectRows[Index];
				if (Row.bUseDescription)
				{
					if (!Row.Description.IsEmpty()) Row.Description = FText::Format(
						NSLOCTEXT("TerItemInfo", "NumberedEffect", "{0}. {1}"), Index + 1, Row.Description);
				}
				else Row.Label = FText::Format(NSLOCTEXT("TerItemInfo", "NumberedEffect", "{0}. {1}"), Index + 1, Row.Label);
			}
			OutRows.Append(MoveTemp(EffectRows));
		}
	}
	else UE_LOG(LogTer, Warning, TEXT("Cannot build equipment info: %s"), *Error);
	if (SetDefinition) SetDefinition->GetInfoRows(Context, OutRows);
}
