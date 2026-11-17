#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/Equipment/TerEquipmentSetDefinition.h"
#include "Items/Equipment/TerEquipmentValidation.h"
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
	Source.SourceLabel = TerEquipmentValidation::Path(&Definition, TEXT("EquipmentEffects"));
	Source.EffectRegistry = EffectRegistry;
	Source.PassiveAbilities = PassiveAbilities;
	for (int32 Index = 0; Index < Effects.Num(); ++Index)
	{
		const auto& Entry = Effects[Index];
		const auto* Row = ResolveEffectRow(Entry, Definition, Index, Error);
		if (!Row)
		{
			return false;
		}
		Source.Effects.Add(FTerEquipmentEffectDefinition::FromRow(Entry, *Row,
			TerEquipmentValidation::Path(&Definition, FString::Printf(TEXT("EquipmentEffects.Effects[%d]"), Index),
				Entry.MagnitudeRow.DataTable, Entry.MagnitudeRow.RowName)));
	}
	OutSource = MoveTemp(Source);
	return true;
}

bool UTerItemFragment_EquipmentEffects::ValidateSetMembership(const UTerItemDefinition& Definition, FString& Error) const
{
	const auto* Equippable = Definition.FindFragment<UTerItemFragment_Equippable>();
	if (SetDefinition && Equippable && Equippable->GetSlotType(Definition).MatchesTag(TerEquipmentSlotTags::BurstModule))
	{
		Error = TerEquipmentValidation::Message(TerEquipmentValidation::Path(&Definition, TEXT("EquipmentEffects.SetDefinition")), TEXT("BurstModule은 세트에 참여할 수 없음"));
		return false;
	}
	return true;
}

const FTerEquipmentEffectRow* UTerItemFragment_EquipmentEffects::ResolveEffectRow(
	const FTerEquipmentEffectEntry& Entry, const UTerItemDefinition& Definition, FString& Error) const
{
	const int32 Index = Effects.IndexOfByPredicate([&Entry](const auto& Candidate)
	{
		return &Candidate == &Entry;
	});
	return ResolveEffectRow(Entry, Definition, Index, Error);
}

const FTerEquipmentEffectRow* UTerItemFragment_EquipmentEffects::ResolveEffectRow(
	const FTerEquipmentEffectEntry& Entry, const UTerItemDefinition& Definition, const int32 Index, FString& Error) const
{
	TArray<FString> Errors;
	const auto* Row = TerEquipmentValidation::CollectRowDeferred<FTerEquipmentEffectRow>(Entry.MagnitudeRow, [&]()
	{
		return TerEquipmentValidation::Path(&Definition,
			FString::Printf(TEXT("EquipmentEffects.Effects[%d].MagnitudeRow"), Index),
			Entry.MagnitudeRow.DataTable, Entry.MagnitudeRow.RowName);
	}, Errors);
	if (!Errors.IsEmpty())
	{
		Error = Errors[0];
		return nullptr;
	}
	return Row;
}

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_EquipmentEffects::ValidateFragment(
	const UTerItemDefinition& Definition, FDataValidationContext& Context) const
{
	using namespace TerEquipmentValidation;
	TArray<FString> Errors;
	FTerEquipmentEffectSource Source;
	Source.ItemRowName = Definition.GetRowName();
	Source.SourceLabel = Path(&Definition, TEXT("EquipmentEffects"));
	Source.EffectRegistry = EffectRegistry;
	EDataValidationResult Result = EDataValidationResult::Valid;
	const auto* Equippable = Definition.FindFragment<UTerItemFragment_Equippable>();
	const FGameplayTag SlotType = Equippable ? Equippable->GetSlotType(Definition) : FGameplayTag();
	if (!Equippable) Errors.Add(Message(Source.SourceLabel + TEXT(".Equippable"), TEXT("Equippable Fragment가 없음")));
	FString MembershipError;
	if (!ValidateSetMembership(Definition, MembershipError)) Errors.Add(MembershipError);
	if (SetDefinition && SetDefinition->IsDataValid(Context) == EDataValidationResult::Invalid)
		Errors.Add(Message(Source.SourceLabel + TEXT(".SetDefinition"), TEXT("세트 정의에 오류가 있음"), SetDefinition->GetPathName(), TEXT("valid SetDefinition")));
	for (int32 Index = 0; Index < Effects.Num(); ++Index)
	{
		const auto& Entry = Effects[Index];
		const FString Location = Path(&Definition, FString::Printf(TEXT("EquipmentEffects.Effects[%d]"), Index), Entry.MagnitudeRow.DataTable, Entry.MagnitudeRow.RowName);
		const auto* Row = CollectRow<FTerEquipmentEffectRow>(Entry.MagnitudeRow, Location + TEXT(".MagnitudeRow"), Errors);
		if (Row && Row->ItemRowName != Definition.GetRowName()) Errors.Add(Message(Location + TEXT(".ItemRowName"), TEXT("아이템 row 이름과 다름"), Row->ItemRowName.ToString(), Definition.GetRowName().ToString()));
		// Validate entry-authored fields even when its selected row cannot be resolved.
		FTerEquipmentEffectDefinition Resolved = FTerEquipmentEffectDefinition::FromRow(
			Entry, Row ? *Row : FTerEquipmentEffectRow(), Location);
		Source.Effects.Reset();
		Source.Effects.Add(MoveTemp(Resolved));
		Result = CombineDataValidationResults(Result, Source.ValidateData(Context, Row != nullptr));
		if (Entry.bMatchEquippedBurstNumber && SlotType.IsValid() &&
			TerEquipmentSlots::GetBurstNumber(SlotType) == 0 && SlotType != TerEquipmentSlotTags::BurstModule_Common)
		{
			Context.AddWarning(FText::FromString(Message(Location + TEXT(".bMatchEquippedBurstNumber"), TEXT("슬롯이 numbered 또는 Common BurstModule이어서야 이벤트가 일치함"))));
		}
		if (Entry.bMatchEquippedBurstNumber && !Entry.EventTag.MatchesTag(TerPlayerEventTags::Burst))
			Context.AddWarning(FText::FromString(Message(Location + TEXT(".EventTag"), TEXT("장착 번호 조건에는 Burst 이벤트가 필요함"), Entry.EventTag.ToString(), TEXT("Ter.Player.Event.Burst"))));
	}
	Source.Effects.Reset();
	Source.PassiveAbilities = PassiveAbilities;
	Result = CombineDataValidationResults(Result, Source.ValidateData(Context));
	return CombineDataValidationResults(Result, Report(Context, Errors));
}
#endif
void UTerItemFragment_EquipmentEffects::GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows,
                                                    const FTerItemInfoContext& Context) const
{
	FString Error;
	const UTerItemDefinition* Definition = Instance.GetDefinition();
	if (!Definition) return;
	FTerEquipmentEffectSource Source;
	if (const auto* Committed = Context.EquippedEffectSources.Find(Instance.GetInstanceId())) Source = *Committed;
	else
	{
		Source.ItemRowName = Definition->GetRowName();
		Source.EffectRegistry = EffectRegistry;
		Source.PassiveAbilities = PassiveAbilities;
		for (int32 Index = 0; Index < Effects.Num(); ++Index)
		{
			const auto& Entry = Effects[Index];
			if (const auto* Row = ResolveEffectRow(Entry, *Definition, Index, Error))
			{
				Source.Effects.Add(FTerEquipmentEffectDefinition::FromRow(Entry, *Row,
					TerEquipmentValidation::Path(Definition, FString::Printf(TEXT("EquipmentEffects.Effects[%d]"), Index),
						Entry.MagnitudeRow.DataTable, Entry.MagnitudeRow.RowName)));
			}
		}
	}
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
	if (SetDefinition) SetDefinition->GetInfoRows(Context, OutRows);
}
