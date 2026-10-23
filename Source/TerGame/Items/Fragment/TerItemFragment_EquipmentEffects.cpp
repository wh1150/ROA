#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/Equipment/TerEquipmentSetDefinition.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemRowData.h"
#include "Items/TerItemTags.h"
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


FTerEquipmentEffectSource UTerItemFragment_EquipmentEffects::GetEffectSource(const UTerItemDefinition& Definition) const
{
	FTerEquipmentEffectSource Source;
	Source.ItemRowName = Definition.GetRowName();
	Source.EffectRegistry = EffectRegistry;
	Source.Effects = Effects;
	Source.PassiveAbilities = PassiveAbilities;
	return Source;
}

bool UTerItemFragment_EquipmentEffects::ValidateSetMembership(FString& Error) const
{
	if (SetTag.IsValid() != (SetDefinition != nullptr) || (SetDefinition && SetDefinition->SetTag != SetTag))
	{
		Error = TEXT("Equipment set tag and definition must both be set and match.");
		return false;
	}
	return !SetDefinition || SetDefinition->ValidateDefinition(Error);
}

const FTerEquipmentEffectRow* UTerItemFragment_EquipmentEffects::ResolveEffectRow(
	const FTerEquipmentEffectEntry& Entry, const UTerItemDefinition& Definition, FString& Error) const
{
	return GetEffectSource(Definition).ResolveEffectRow(Entry, Error);
}

bool UTerItemFragment_EquipmentEffects::ValidateLoadedEffects(const UTerItemDefinition& Definition,
                                                              FString& Error) const
{
	return GetEquipmentData(Definition, Error) && ValidateSetMembership(Error) && GetEffectSource(Definition).
		ValidateLoadedEffects(Error);
}

bool UTerItemFragment_EquipmentEffects::BuildEffectSpecs(UAbilitySystemComponent& ASC,
                                                         const UTerItemDefinition& Definition, UObject* SourceObject,
                                                         TArray<FGameplayEffectSpecHandle>& Specs, FString& Error) const
{
	return ValidateLoadedEffects(Definition, Error) && GetEffectSource(Definition).BuildEffectSpecs(
		ASC, SourceObject, Specs, Error);
}

bool UTerItemFragment_EquipmentEffects::BuildEventEffectSpec(const FTerEquipmentEffectEntry& Entry,
                                                             UAbilitySystemComponent& ASC,
                                                             UAbilitySystemComponent& Target,
                                                             const UTerItemDefinition& Definition,
                                                             UObject* SourceObject, FGameplayEffectSpecHandle& Spec,
                                                             FString& Error) const
{
	return GetEffectSource(Definition).BuildEventEffectSpec(Entry, ASC, Target, SourceObject, Spec, Error);
}
#if WITH_EDITOR
EDataValidationResult UTerItemFragment_EquipmentEffects::ValidateFragment(
	const UTerItemDefinition& Definition, FDataValidationContext& Context) const
{
	FString Error;
	EDataValidationResult Result = GetEffectSource(Definition).ValidateData(Context);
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
	auto& Power = OutRows.AddDefaulted_GetRef();
	Power.KeyTag = TerItemTags::Info_PowerCost;
	Power.Label = NSLOCTEXT("TerItemInfo", "PowerCost", "Power cost");
	Power.Value = FText::AsNumber(Data->PowerCost);
	GetEffectSource(*Definition).GetInfoRows(OutRows);
	if (SetDefinition) SetDefinition->GetInfoRows(Context, OutRows);
}
