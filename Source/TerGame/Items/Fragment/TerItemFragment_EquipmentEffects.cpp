#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/Equipment/TerEquipmentSetDefinition.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemRowData.h"
#include "Items/TerItemTags.h"
#include "TerLogChannels.h"
#include "Misc/DataValidation.h"

const FTerEquipmentRow* UTerItemFragment_EquipmentEffects::GetEquipmentData(const UTerItemDefinition& Definition, FString& OutError) const
{
	if (!EquipmentTable || EquipmentTable->GetRowStruct() != FTerEquipmentRow::StaticStruct() || Definition.GetRowName().IsNone())
	{
		OutError = TEXT("EquipmentEffects requires an EquipmentTable of FTerEquipmentRow and a common RowName.");
		return nullptr;
	}
	const FTerEquipmentRow* Row = EquipmentTable->FindRow<FTerEquipmentRow>(Definition.GetRowName(), TEXT("EquipmentEffects"), false);
	if (!Row)
	{
		OutError = FString::Printf(TEXT("Equipment row '%s' is missing in '%s'."), *Definition.GetRowName().ToString(), *EquipmentTable->GetName());
		return nullptr;
	}
	if (!FMath::IsFinite(Row->PowerCost) || Row->PowerCost < 0.0f)
	{
		OutError = TEXT("Equipment PowerCost must be finite and nonnegative.");
		return nullptr;
	}

	return Row;
}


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

bool UTerItemFragment_EquipmentEffects::ValidateSetMembership(FString& Error) const
{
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

bool UTerItemFragment_EquipmentEffects::ValidateLoadedEffects(const UTerItemDefinition& Definition,
                                                              FString& Error) const
{
	FTerEquipmentEffectSource Source;
	return GetEquipmentData(Definition, Error) && ValidateSetMembership(Error) &&
		GetEffectSource(Definition, Source, Error) && Source.ValidateLoadedEffects(Error);
}

bool UTerItemFragment_EquipmentEffects::BuildEffectSpecs(UAbilitySystemComponent& ASC,
                                                         const UTerItemDefinition& Definition, UObject* SourceObject,
                                                         TArray<FGameplayEffectSpecHandle>& Specs, FString& Error) const
{
	Specs.Reset();
	FTerEquipmentEffectSource Source;
	return GetEquipmentData(Definition, Error) && ValidateSetMembership(Error) &&
		GetEffectSource(Definition, Source, Error) && Source.BuildEffectSpecs(ASC, SourceObject, Specs, Error);
}

bool UTerItemFragment_EquipmentEffects::BuildEventEffectSpec(const FTerEquipmentEffectEntry& Entry,
                                                             UAbilitySystemComponent& ASC,
                                                             UAbilitySystemComponent& Target,
                                                             const UTerItemDefinition& Definition,
                                                             UObject* SourceObject, FGameplayEffectSpecHandle& Spec,
                                                             FString& Error) const
{
	Spec = FGameplayEffectSpecHandle();
	const auto* Row = ResolveEffectRow(Entry, Definition, Error);
	if (!Row) return false;
	FTerEquipmentEffectSource Source;
	Source.ItemRowName = Definition.GetRowName();
	Source.EffectRegistry = EffectRegistry;
	return Source.BuildEventEffectSpec(FTerEquipmentEffectDefinition::FromRow(Entry, *Row), ASC, Target, SourceObject, Spec, Error);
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
	if (!Definition.FindFragment<UTerItemFragment_Equippable>() || !GetEquipmentData(Definition, Error) || !
		ValidateSetMembership(Error))
	{
		Context.AddError(FText::FromString(Error.IsEmpty() ? TEXT("EquipmentEffects requires Equippable.") : Error));
		Result = EDataValidationResult::Invalid;
	}
	return Result;
}
#endif
void UTerItemFragment_EquipmentEffects::GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows,
                                                    const FTerItemInfoContext& Context) const
{
	FString Error;
	const UTerItemDefinition* Definition = Instance.GetDefinition();
	const FTerEquipmentRow* Data = Definition ? GetEquipmentData(*Definition, Error) : nullptr;
	if (!Data) return;
	auto& Header = OutRows.AddDefaulted_GetRef();
	Header.KeyTag = TerItemTags::Info_PowerCost;
	Header.bUseDescription = true;
	Header.Description = NSLOCTEXT("TerItemInfo", "EquipmentSection", "[장비 정보]");
	auto& Power = OutRows.AddDefaulted_GetRef();
	Power.KeyTag = TerItemTags::Info_PowerCost;
	Power.Label = NSLOCTEXT("TerItemInfo", "PowerCost", "Power cost");
	Power.Value = FText::AsNumber(Data->PowerCost);
	FTerEquipmentEffectSource Source;
	if (GetEffectSource(*Definition, Source, Error))
	{
		TArray<FTerItemInfoRow> EffectRows;
		Source.GetInfoRows(EffectRows);
		if (!EffectRows.IsEmpty())
		{
			auto& EffectsHeader = OutRows.AddDefaulted_GetRef();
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
