#include "Player/Data/TerMovementModifierSet.h"

#include "AbilitySystemComponent.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerMovementModifierSet)

#define LOCTEXT_NAMESPACE "TerMovementModifierSet"

float UTerMovementModifierSet::CalculateSpeedMultiplier(const UAbilitySystemComponent* AbilitySystem) const
{
	float Result = 1.0f;
	if (!AbilitySystem)
	{
		return Result;
	}

	for (const FTerMovementSpeedRule& Rule : SpeedRules)
	{
		if (Rule.RequiredTag.IsValid() && AbilitySystem->HasMatchingGameplayTag(Rule.RequiredTag))
		{
			Result = FMath::Min(Result, FMath::Clamp(Rule.SpeedMultiplier, 0.01f, 1.0f));
		}
	}
	return Result;
}

bool UTerMovementModifierSet::ShouldBlockMovementInput(const UAbilitySystemComponent* AbilitySystem) const
{
	if (!AbilitySystem)
	{
		return false;
	}

	for (const FTerMovementSpeedRule& Rule : SpeedRules)
	{
		if (Rule.bBlockMovementInput && Rule.RequiredTag.IsValid() && AbilitySystem->HasMatchingGameplayTag(Rule.RequiredTag))
		{
			return true;
		}
	}
	return false;
}

#if WITH_EDITOR
EDataValidationResult UTerMovementModifierSet::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	if (SpeedRules.IsEmpty())
	{
		Context.AddError(LOCTEXT("MissingSpeedRules", "Movement modifier set must contain at least one speed rule."));
		Result = EDataValidationResult::Invalid;
	}
	TSet<FGameplayTag> SeenTags;
	for (int32 RuleIndex = 0; RuleIndex < SpeedRules.Num(); ++RuleIndex)
	{
		const FTerMovementSpeedRule& Rule = SpeedRules[RuleIndex];
		if (!Rule.RequiredTag.IsValid())
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingRuleTag", "Movement speed rule {0} must specify a RequiredTag."),
				FText::AsNumber(RuleIndex)));
			Result = EDataValidationResult::Invalid;
		}
		else if (SeenTags.Contains(Rule.RequiredTag))
		{
			Context.AddError(FText::Format(
				LOCTEXT("DuplicateRuleTag", "Movement speed rule tag {0} is duplicated."),
				FText::FromString(Rule.RequiredTag.ToString())));
			Result = EDataValidationResult::Invalid;
		}
		SeenTags.Add(Rule.RequiredTag);

		if (!FMath::IsFinite(Rule.SpeedMultiplier) || Rule.SpeedMultiplier <= 0.0f || Rule.SpeedMultiplier > 1.0f)
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidRuleMultiplier", "Movement speed rule {0} multiplier must be finite and in (0, 1]."),
				FText::AsNumber(RuleIndex)));
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
