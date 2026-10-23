#include "Items/Equipment/TerEquipmentSetDefinition.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "Items/TerItemActionTypes.h"
#include "Misc/DataValidation.h"

FTerEquipmentEffectSource UTerEquipmentSetDefinition::GetEffectSource(int32 Index) const
{
	FTerEquipmentEffectSource Source;
	Source.SetTag = SetTag;
	Source.Effects = Stages[Index].Effects;
	Source.EffectRegistry = Stages[Index].EffectRegistry;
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
	for (const auto& Stage : Summary.Stages)
	{
		auto& Header = Rows.AddDefaulted_GetRef();
		Header.KeyTag = SetTag;
		Header.bUseDescription = true;
		Header.Description = FText::Format(NSLOCTEXT("TerEquipmentSet", "Stage", "{0} ({1}/{2}) — {3}"),
		                                   DisplayName, Summary.EquippedCount, Stage.RequiredCount,
		                                   Stage.bActive
			                                   ? NSLOCTEXT("TerEquipmentSet", "Active", "Active")
			                                   : NSLOCTEXT("TerEquipmentSet", "Inactive", "Inactive"));
		for (const FText& Text : Stage.EffectDescriptions)
		{
			auto& Row = Rows.AddDefaulted_GetRef();
			Row.KeyTag = SetTag;
			Row.bUseDescription = true;
			Row.Description = Text;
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
