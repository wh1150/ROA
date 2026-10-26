#include "Items/Equipment/TerEquipmentSetDefinition.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "Items/TerItemActionTypes.h"
#include "Items/TerItemTags.h"
#include "Misc/DataValidation.h"

FTerEquipmentEffectSource UTerEquipmentSetDefinition::GetEffectSource(int32 Index) const
{
	FTerEquipmentEffectSource Source;
	Source.SetTag = SetTag;
	Source.Effects = Stages[Index].EffectDefinitions;
	Source.EffectRegistry = EffectRegistry;
	for (int32 EffectIndex = 0; EffectIndex < Source.Effects.Num(); ++EffectIndex)
		Source.Effects[EffectIndex].SourceLabel = FString::Printf(TEXT("%s stage %d (requires %d), effect %d"),
			*GetPathName(), Index, Stages[Index].RequiredCount, EffectIndex);
	for (const auto& Ability : Stages[Index].PassiveAbilities) Source.PassiveAbilities.Add(Ability.Get());
	return Source;
}

bool UTerEquipmentSetDefinition::ValidateDefinition(FString& Error) const
{
	if (!SetTag.IsValid() || DisplayName.IsEmpty() || Stages.IsEmpty())
	{
		Error = TEXT("Set requires a tag, display name and stages.");
		return false;
	}
	int32 Previous = 0;
	for (int32 Index = 0; Index < Stages.Num(); ++Index)
	{
		if (Stages[Index].RequiredCount <= Previous)
		{
			Error = TEXT("Set thresholds must be positive and strictly increasing.");
			return false;
		}
		Previous = Stages[Index].RequiredCount;
		if (!GetEffectSource(Index).ValidateLoadedEffects(Error)) return false;
	}
	return true;
}

FTerEquipmentSetSummary UTerEquipmentSetDefinition::MakeSummary(int32 Count) const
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
		TArray<FTerItemInfoRow> Rows;
		GetEffectSource(Index).GetInfoRows(Rows);
		for (const auto& Row : Rows)
			Stage.EffectDescriptions.Add(Row.bUseDescription
				                             ? Row.Description
				                             : FText::Format(
					                             NSLOCTEXT("TerEquipmentSet", "Effect", "{0}: {1}"), Row.Label,
					                             Row.Value));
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
	FString Error;
	if (!ValidateDefinition(Error))
	{
		Context.AddError(FText::FromString(Error));
		Result = EDataValidationResult::Invalid;
	}
	for (int32 Index = 0; Index < Stages.Num(); ++Index)
		if (GetEffectSource(Index).ValidateData(Context) == EDataValidationResult::Invalid) Result =
			EDataValidationResult::Invalid;
	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}
#endif
