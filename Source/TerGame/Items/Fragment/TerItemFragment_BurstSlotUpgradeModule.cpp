#include "Items/Fragment/TerItemFragment_BurstSlotUpgradeModule.h"

#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Items/Equipment/TerEquipmentValidation.h"
#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_BurstSlotUpgradeModule)

namespace TerItemFragment_BurstSlotUpgradeModulePrivate
{
	// Must match the ordered array in GetDescriptionArgumentNames below.
	constexpr int32 DamageMultiplierArgumentIndex = 0;
	constexpr int32 PoiseDamageMultiplierArgumentIndex = 1;
	constexpr int32 DescriptionArgumentCount = 2;
	static_assert(PoiseDamageMultiplierArgumentIndex + 1 == DescriptionArgumentCount);
}

TConstArrayView<FString> FTerBurstModifierRow::GetDescriptionArgumentNames()
{
	static const FString Names[] = {TEXT("DamageMultiplier"), TEXT("PoiseDamageMultiplier")};
	static_assert(UE_ARRAY_COUNT(Names) == TerItemFragment_BurstSlotUpgradeModulePrivate::DescriptionArgumentCount);
	return Names;
}

namespace TerItemFragment_BurstSlotUpgradeModulePrivate
{
	FFormatNamedArguments GetArguments(const FTerBurstModifierRow& Row)
	{
		FFormatNamedArguments Arguments;
		const auto Names = FTerBurstModifierRow::GetDescriptionArgumentNames();
		Arguments.Add(Names[DamageMultiplierArgumentIndex], FText::AsNumber(Row.DamageMultiplier));
		Arguments.Add(Names[PoiseDamageMultiplierArgumentIndex], FText::AsNumber(Row.PoiseDamageMultiplier));
		return Arguments;
	}
	const FTerBurstModifierRow* CollectData(const UTerItemFragment_BurstSlotUpgradeModule& Fragment,
		const UTerItemDefinition& Definition, TArray<FString>& Errors, bool bEditor)
	{
		using namespace TerEquipmentValidation;
		FDataTableRowHandle Handle;
		Handle.DataTable = Fragment.BurstModifierTable;
		Handle.RowName = Definition.GetRowName();
		const auto MakeLocation = [&]()
		{
			return Path(&Definition, TEXT("BurstSlotUpgradeModule.BurstModifierTable"), Handle.DataTable, Handle.RowName);
		};
		const FTerBurstModifierRow* Row = nullptr;
		if (Handle.DataTable)
		{
			const bool bCorrectStruct = Handle.DataTable->GetRowStruct() == FTerBurstModifierRow::StaticStruct();
			if (!bCorrectStruct)
			{
				Errors.Add(Message(MakeLocation() + TEXT(".RowStruct"), TEXT("row 형식이 다름"),
					GetNameSafe(Handle.DataTable->GetRowStruct()), FTerBurstModifierRow::StaticStruct()->GetName()));
			}
			if (Handle.RowName.IsNone())
				Errors.Add(Message(Path(&Definition, TEXT("ItemDefinition.CommonDataRow.RowName")), TEXT("버스트 테이블 조회에 사용할 아이템 RowName이 지정되지 않음")));
			if (bCorrectStruct && !Handle.RowName.IsNone())
			{
				Row = Handle.DataTable->FindRow<FTerBurstModifierRow>(Handle.RowName, TEXT("EquipmentResolution"), false);
				if (!Row)
				{
					Errors.Add(Message(MakeLocation(), TEXT("ItemDefinition.CommonDataRow.RowName으로 찾는 row가 버스트 테이블에 없음")));
				}
			}
		}
		if (!bEditor) return Row;
		if (!Fragment.BurstModifierTable && !Fragment.Module)
			Errors.Add(Message(Path(&Definition, TEXT("BurstSlotUpgradeModule.BurstModifierTable / Module")), TEXT("배율 테이블과 강화 모듈 중 하나 이상을 지정해야 함")));
		const auto* Equippable = Definition.FindFragment<UTerItemFragment_Equippable>();
		const FGameplayTag SlotType = Equippable ? Equippable->GetSlotType(Definition) : FGameplayTag();
		if (!Equippable)
		{
			Errors.Add(Message(Path(&Definition, TEXT("BurstSlotUpgradeModule.Equippable")), TEXT("Equippable Fragment가 없음")));
		}
		else if (SlotType.IsValid() && TerEquipmentSlots::GetBurstNumber(SlotType) == 0 && SlotType != TerEquipmentSlotTags::BurstModule_Common)
		{
			Errors.Add(Message(Path(&Definition, TEXT("Equippable.EquipmentTable.SlotType")), TEXT("버스트 모듈을 지원하지 않는 슬롯"), SlotType.ToString(), TEXT("Ter.Item.Equipment.Slot.BurstModule.1~4 / Ter.Item.Equipment.Slot.BurstModule.Common")));
		}
		if (Row)
		{
			for (const auto& Pair : {TPair<const TCHAR*, float>(TEXT("DamageMultiplier"), Row->DamageMultiplier), TPair<const TCHAR*, float>(TEXT("PoiseDamageMultiplier"), Row->PoiseDamageMultiplier)})
			{
				if (!FMath::IsFinite(Pair.Value))
				{
					Errors.Add(Message(MakeLocation() + TEXT(".") + Pair.Key, TEXT("배율이 유한하지 않음"), LexToString(Pair.Value), TEXT("finite")));
				}
				if (Pair.Value < 0.0f)
				{
					Errors.Add(Message(MakeLocation() + TEXT(".") + Pair.Key, TEXT("배율이 음수임"), LexToString(Pair.Value), TEXT(">= 0")));
				}
			}
		}
		return Row;
	}

}

const FTerBurstModifierRow* UTerItemFragment_BurstSlotUpgradeModule::ResolveRow(
	const UTerItemDefinition& Definition, FString& OutError) const
{
	TArray<FString> Errors;
	const auto* Row = TerItemFragment_BurstSlotUpgradeModulePrivate::CollectData(*this, Definition, Errors, false);
	if (!Errors.IsEmpty()) { OutError = Errors[0]; return nullptr; }
	return Row;
}

bool UTerItemFragment_BurstSlotUpgradeModule::GetModifiers(const UTerItemDefinition& Definition,
	FTerBurstModifiers& OutModifiers, FString& OutError) const
{
	OutModifiers = FTerBurstModifiers();
	if (!BurstModifierTable) return true;
	const auto* Row = ResolveRow(Definition, OutError);
	if (!Row) return false;
	OutModifiers.DamageMultiplier = Row->DamageMultiplier;
	OutModifiers.PoiseDamageMultiplier = Row->PoiseDamageMultiplier;
	return true;
}

void UTerItemFragment_BurstSlotUpgradeModule::GetInfoRows(const UTerItemInstance& Instance,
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
		FFormatNamedArguments Arguments = TerItemFragment_BurstSlotUpgradeModulePrivate::GetArguments(*Row);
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
EDataValidationResult UTerItemFragment_BurstSlotUpgradeModule::ValidateFragment(
	const UTerItemDefinition& Definition, FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	const auto* Row = TerItemFragment_BurstSlotUpgradeModulePrivate::CollectData(*this, Definition, Errors, true);
	const auto Result = TerEquipmentValidation::Report(Context, Errors);
	if (!Row) return Result;
	const FFormatNamedArguments Arguments = TerItemFragment_BurstSlotUpgradeModulePrivate::GetArguments(*Row);
	TArray<FString> Names;
	FTextFormat(Row->Description).GetFormatArgumentNames(Names);
	for (const FString& Name : Names)
	{
		if (!Arguments.Contains(Name))
		{
			Context.AddWarning(FText::FromString(FString::Printf(
				TEXT("%s: 알 수 없는 인자 %s를 빈 값으로 표시함"), *TerEquipmentValidation::Path(&Definition, TEXT("BurstSlotUpgradeModule.BurstModifierTable.Description"), BurstModifierTable, Definition.GetRowName()), *Name)));
		}
	}
	return Result;
}
#endif
