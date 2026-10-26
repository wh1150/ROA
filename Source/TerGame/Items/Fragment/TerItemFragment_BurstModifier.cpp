#include "Items/Fragment/TerItemFragment_BurstModifier.h"

#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

namespace TerItemFragment_BurstModifierPrivate
{
	FFormatNamedArguments GetArguments(const FTerBurstModifierRow& Row)
	{
		FFormatNamedArguments Arguments;
		Arguments.Add(TEXT("DamageMultiplier"), FText::AsNumber(Row.DamageMultiplier));
		Arguments.Add(TEXT("PoiseDamageMultiplier"), FText::AsNumber(Row.PoiseDamageMultiplier));
		return Arguments;
	}
}

const FTerBurstModifierRow* UTerItemFragment_BurstModifier::ResolveRow(
	const UTerItemDefinition& Definition, FString& OutError) const
{
	const auto* Equippable = Definition.FindFragment<UTerItemFragment_Equippable>();
	if (!Equippable || (TerEquipmentSlots::GetBurstNumber(Equippable->SlotType) == 0 &&
		Equippable->SlotType != TerEquipmentSlotTags::BurstModule_Common))
	{
		OutError = TEXT("BurstModifier requires a numbered or Common BurstModule Equippable type.");
		return nullptr;
	}
	if (!ModifierRow.DataTable || ModifierRow.DataTable->GetRowStruct() != FTerBurstModifierRow::StaticStruct() ||
		ModifierRow.RowName.IsNone())
	{
		OutError = TEXT("BurstModifier requires a selected FTerBurstModifierRow.");
		return nullptr;
	}
	const auto* Row = ModifierRow.DataTable->FindRow<FTerBurstModifierRow>(ModifierRow.RowName, TEXT("BurstModifier"), false);
	if (!Row || Definition.GetRowName().IsNone() || Row->ItemRowName != Definition.GetRowName())
	{
		OutError = FString::Printf(TEXT("BurstModifier row '%s': expected ItemRowName '%s'."),
			*ModifierRow.RowName.ToString(), *Definition.GetRowName().ToString());
		return nullptr;
	}
	FTerBurstModifiers Values;
	Values.DamageMultiplier = Row->DamageMultiplier;
	Values.PoiseDamageMultiplier = Row->PoiseDamageMultiplier;
	if (!Values.IsValid())
	{
		OutError = TEXT("BurstModifier multipliers must be finite and nonnegative.");
		return nullptr;
	}
	return Row;
}

bool UTerItemFragment_BurstModifier::GetModifiers(const UTerItemDefinition& Definition,
	FTerBurstModifiers& OutModifiers, FString& OutError) const
{
	OutModifiers = FTerBurstModifiers();
	const auto* Row = ResolveRow(Definition, OutError);
	if (!Row) return false;
	OutModifiers.DamageMultiplier = Row->DamageMultiplier;
	OutModifiers.PoiseDamageMultiplier = Row->PoiseDamageMultiplier;
	return true;
}

void UTerItemFragment_BurstModifier::GetInfoRows(const UTerItemInstance& Instance,
	TArray<FTerItemInfoRow>& OutRows, const FTerItemInfoContext& Context) const
{
	const UTerItemDefinition* Definition = Instance.GetDefinition();
	FString Error;
	const auto* Row = Definition ? ResolveRow(*Definition, Error) : nullptr;
	if (!Row) return;
	FTerItemInfoRow Header;
	Header.KeyTag = TerItemTags::Info_Section;
	Header.bUseDescription = true;
	Header.Description = NSLOCTEXT("TerItemInfo", "BurstModifiers", "[버스트 수정자]");
	OutRows.Add(MoveTemp(Header));
	if (!Row->Description.IsEmpty())
	{
		FFormatNamedArguments Arguments = TerItemFragment_BurstModifierPrivate::GetArguments(*Row);
		TArray<FString> Names;
		const FTextFormat Format(Row->Description);
		Format.GetFormatArgumentNames(Names);
		for (const FString& Name : Names)
		{
			if (!Arguments.Contains(Name)) Arguments.Add(Name, FText::GetEmpty());
		}
		FTerItemInfoRow Info;
		Info.bUseDescription = true;
		Info.Description = FText::Format(Format, Arguments);
		OutRows.Add(MoveTemp(Info));
	}
	else
	{
		FTerItemInfoRow Damage;
		Damage.Label = NSLOCTEXT("TerItemInfo", "BurstDamageMultiplier", "피해 배율");
		Damage.Value = FText::AsNumber(Row->DamageMultiplier);
		OutRows.Add(MoveTemp(Damage));
		FTerItemInfoRow Poise;
		Poise.Label = NSLOCTEXT("TerItemInfo", "BurstPoiseDamageMultiplier", "강인도 피해 배율");
		Poise.Value = FText::AsNumber(Row->PoiseDamageMultiplier);
		OutRows.Add(MoveTemp(Poise));
	}
}

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_BurstModifier::ValidateFragment(
	const UTerItemDefinition& Definition, FDataValidationContext& Context) const
{
	FString Error;
	const auto* Row = ResolveRow(Definition, Error);
	if (!Row)
	{
		Context.AddError(FText::FromString(Error));
		return EDataValidationResult::Invalid;
	}
	const FFormatNamedArguments Arguments = TerItemFragment_BurstModifierPrivate::GetArguments(*Row);
	TArray<FString> Names;
	FTextFormat(Row->Description).GetFormatArgumentNames(Names);
	for (const FString& Name : Names)
	{
		if (!Arguments.Contains(Name))
		{
			Context.AddWarning(FText::FromString(FString::Printf(
				TEXT("BurstModifier description: unknown argument '%s'; displayed as empty."), *Name)));
		}
	}
	return EDataValidationResult::Valid;
}
#endif
