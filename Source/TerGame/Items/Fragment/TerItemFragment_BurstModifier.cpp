#include "Items/Fragment/TerItemFragment_BurstModifier.h"

#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Items/Equipment/TerEquipmentValidation.h"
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
	const FTerBurstModifierRow* CollectData(const UTerItemFragment_BurstModifier& Fragment,
		const UTerItemDefinition& Definition, TArray<FString>& Errors, bool bEditor)
	{
		using namespace TerEquipmentValidation;
		const FString Location = Path(&Definition, TEXT("BurstModifier.ModifierRow"), Fragment.ModifierRow.DataTable, Fragment.ModifierRow.RowName);
		const auto* Row = CollectRow<FTerBurstModifierRow>(Fragment.ModifierRow, Location, Errors);
		if (!bEditor) return Row;
		const auto* Equippable = Definition.FindFragment<UTerItemFragment_Equippable>();
		if (!Equippable) Errors.Add(Message(Path(&Definition, TEXT("BurstModifier.Equippable")), TEXT("Equippable Fragment가 없음")));
		else if (TerEquipmentSlots::GetBurstNumber(Equippable->SlotType) == 0 && Equippable->SlotType != TerEquipmentSlotTags::BurstModule_Common)
			Errors.Add(Message(Path(&Definition, TEXT("BurstModifier.Equippable.SlotType")), TEXT("버스트 수정자를 지원하지 않는 슬롯"), Equippable->SlotType.ToString(), TEXT("numbered / Common BurstModule")));
		if (Row)
		{
			if (Row->ItemRowName != Definition.GetRowName()) Errors.Add(Message(Location + TEXT(".ItemRowName"), TEXT("아이템 row 이름과 다름"), Row->ItemRowName.ToString(), Definition.GetRowName().ToString()));
			for (const auto& Pair : {TPair<const TCHAR*, float>(TEXT("DamageMultiplier"), Row->DamageMultiplier), TPair<const TCHAR*, float>(TEXT("PoiseDamageMultiplier"), Row->PoiseDamageMultiplier)})
			{
				if (!FMath::IsFinite(Pair.Value)) Errors.Add(Message(Location + TEXT(".") + Pair.Key, TEXT("배율이 유한하지 않음"), LexToString(Pair.Value), TEXT("finite")));
				if (Pair.Value < 0.0f) Errors.Add(Message(Location + TEXT(".") + Pair.Key, TEXT("배율이 음수임"), LexToString(Pair.Value), TEXT(">= 0")));
			}
		}
		return Row;
	}

}

const FTerBurstModifierRow* UTerItemFragment_BurstModifier::ResolveRow(
	const UTerItemDefinition& Definition, FString& OutError) const
{
	TArray<FString> Errors;
	const auto* Row = TerItemFragment_BurstModifierPrivate::CollectData(*this, Definition, Errors, false);
	if (!Errors.IsEmpty()) { OutError = Errors[0]; return nullptr; }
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
	TArray<FString> Errors;
	const auto* Row = TerItemFragment_BurstModifierPrivate::CollectData(*this, Definition, Errors, true);
	const auto Result = TerEquipmentValidation::Report(Context, Errors);
	if (!Row) return Result;
	const FFormatNamedArguments Arguments = TerItemFragment_BurstModifierPrivate::GetArguments(*Row);
	TArray<FString> Names;
	FTextFormat(Row->Description).GetFormatArgumentNames(Names);
	for (const FString& Name : Names)
	{
		if (!Arguments.Contains(Name))
		{
			Context.AddWarning(FText::FromString(FString::Printf(
				TEXT("%s: 알 수 없는 인자 %s를 빈 값으로 표시함"), *TerEquipmentValidation::Path(&Definition, TEXT("BurstModifier.ModifierRow.Description"), ModifierRow.DataTable, ModifierRow.RowName), *Name)));
		}
	}
	return Result;
}
#endif
