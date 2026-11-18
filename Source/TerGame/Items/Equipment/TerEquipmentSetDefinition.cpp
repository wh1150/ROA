#include "Items/Equipment/TerEquipmentSetDefinition.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "Items/TerItemActionTypes.h"
#include "Items/TerItemTags.h"
#include "Items/Equipment/TerEquipmentValidation.h"
#include "Misc/DataValidation.h"

FTerEquipmentEffectSource UTerEquipmentSetDefinition::GetEffectSource(int32 Index) const
{
	FTerEquipmentEffectSource Source;
	Source.SetTag = SetTag;
	Source.SourceLabel = TerEquipmentValidation::Path(this, FString::Printf(TEXT("SetDefinition.Stages[%d]"), Index));
	Source.Effects = Stages[Index].EffectDefinitions;
	Source.EffectRegistry = EffectRegistry;
	for (int32 EffectIndex = 0; EffectIndex < Source.Effects.Num(); ++EffectIndex)
		Source.Effects[EffectIndex].SourceLabel = TerEquipmentValidation::Path(this,
			FString::Printf(TEXT("SetDefinition.Stages[%d].EffectDefinitions[%d]"), Index, EffectIndex));
	for (const auto& Ability : Stages[Index].PassiveAbilities) Source.PassiveAbilities.Add(Ability.Get());
	return Source;
}

namespace TerEquipmentSetDefinitionPrivate
{
	void CollectDefinitionErrors(const UTerEquipmentSetDefinition& Definition, TArray<FString>& Errors)
	{
		using namespace TerEquipmentValidation;
		if (!Definition.SetTag.IsValid()) Errors.Add(Message(Path(&Definition, TEXT("SetDefinition.SetTag")), TEXT("세트 태그가 지정되지 않음")));
		if (Definition.DisplayName.IsEmpty()) Errors.Add(Message(Path(&Definition, TEXT("SetDefinition.DisplayName")), TEXT("표시 이름이 비어 있음")));
		if (Definition.Stages.IsEmpty()) Errors.Add(Message(Path(&Definition, TEXT("SetDefinition.Stages")), TEXT("세트 단계가 없음")));
		for (int32 Index = 0; Index < Definition.Stages.Num(); ++Index)
		{
			const int32 Count = Definition.Stages[Index].RequiredCount;
			const FString Location = Path(&Definition, FString::Printf(TEXT("SetDefinition.Stages[%d].RequiredCount"), Index));
			if (Count < 1) Errors.Add(Message(Location, TEXT("단계 요구 개수는 양수여야 함"), LexToString(Count), TEXT(">= 1")));
			if (Index > 0 && Count <= Definition.Stages[Index - 1].RequiredCount)
				Errors.Add(Message(Location, TEXT("이전 단계보다 요구 개수가 커야 함"), LexToString(Count), FString::Printf(TEXT("> %d"), Definition.Stages[Index - 1].RequiredCount)));
		}
	}
}

FTerEquipmentSetSummary UTerEquipmentSetDefinition::MakeSummary(int32 Count) const
{
	return MakeSummary(Count, TConstArrayView<const FTerEquipmentEffectSource*>());
}

FTerEquipmentSetSummary UTerEquipmentSetDefinition::MakeSummary(const int32 Count,
	TConstArrayView<const FTerEquipmentEffectSource*> ActiveSources) const
{
	FTerEquipmentSetSummary Summary;
	Summary.SetTag = SetTag;
	Summary.DisplayName = DisplayName;
	Summary.EquippedCount = Count;
	for (int32 Index = 0; Index < Stages.Num(); ++Index)
	{
		auto& Stage = Summary.Stages.AddDefaulted_GetRef();
		Stage.RequiredCount = Stages[Index].RequiredCount;
		Stage.bEligible = Count >= Stage.RequiredCount;
		const FTerEquipmentEffectSource* ActiveSource = ActiveSources.IsValidIndex(Index) ? ActiveSources[Index] : nullptr;
		Stage.bActive = ActiveSource != nullptr;
		TArray<FTerItemInfoRow> Rows;
		if (ActiveSource)
		{
			ActiveSource->GetInfoRows(Rows);
		}
		else
		{
			GetEffectSource(Index).GetInfoRows(Rows);
		}
		for (const auto& Row : Rows)
		{
			Stage.EffectDescriptions.Add(Row.bUseDescription && !Row.bIsAttributeEffect ? Row.Description
				: FText::Format(NSLOCTEXT("TerEquipmentSet", "Effect", "{0}: {1}"), Row.Label, Row.Value));
		}
	}
	return Summary;
}

void UTerEquipmentSetDefinition::GetInfoRows(const FTerItemInfoContext& Context, TArray<FTerItemInfoRow>& Rows) const
{
	const auto* Current = Context.EquipmentSets.FindByPredicate([this](const auto& S) { return S.SetTag == SetTag; });
	const FTerEquipmentSetSummary Summary = Current ? *Current : MakeSummary(0);
	auto& SetHeader = Rows.AddDefaulted_GetRef();
	SetHeader.KeyTag = TerItemTags::Info_Section;
	SetHeader.bUseDescription = true;
	SetHeader.Description = FText::Format(NSLOCTEXT("TerEquipmentSet", "Section", "[세트 효과: {0}]"), DisplayName);
	for (const auto& Stage : Summary.Stages)
	{
		auto& Header = Rows.AddDefaulted_GetRef();
		Header.KeyTag = TerItemTags::Info_Section;
		Header.bUseDescription = true;
		Header.Description = FText::Format(NSLOCTEXT("TerEquipmentSet", "StageStatus", "  {0}개 효과 ({1}/{0}) — {2}"),
		                                   Stage.RequiredCount, Summary.EquippedCount,
		                                   Stage.bActive
			                                   ? NSLOCTEXT("TerEquipmentSet", "StageActive", "활성")
			                                   : Stage.bEligible
			                                   ? NSLOCTEXT("TerEquipmentSet", "StageEligibleInactive", "조건 충족 · 비활성")
			                                   : NSLOCTEXT("TerEquipmentSet", "StageUnmet", "미충족"));
		for (int32 Index = 0; Index < Stage.EffectDescriptions.Num(); ++Index)
		{
			auto& Row = Rows.AddDefaulted_GetRef();
			Row.KeyTag = SetTag;
			Row.bUseDescription = true;
			const FText& Text = Stage.EffectDescriptions[Index];
			Row.Description = Text.IsEmpty() ? FText() : FText::Format(
				NSLOCTEXT("TerEquipmentSet", "NumberedEffect", "    {0}. {1}"), Index + 1, Text);
		}
	}
}
#if WITH_EDITOR
EDataValidationResult UTerEquipmentSetDefinition::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	TArray<FString> Errors;
	TerEquipmentSetDefinitionPrivate::CollectDefinitionErrors(*this, Errors);
	Result = CombineDataValidationResults(Result, TerEquipmentValidation::Report(Context, Errors));
	for (int32 Index = 0; Index < Stages.Num(); ++Index)
		if (GetEffectSource(Index).ValidateData(Context) == EDataValidationResult::Invalid) Result =
			EDataValidationResult::Invalid;
	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}
#endif
