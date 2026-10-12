#include "Items/Fragment/TerItemFragment_Consumable.h"

#include "GameplayEffect.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemTags.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_Consumable)

#define LOCTEXT_NAMESPACE "TerItemFragment_Consumable"

void FTerConsumableEffectEntry::GatherRequiredSetByCallerTags(
	const UGameplayEffect& Effect,
	FGameplayTagContainer& OutRequiredTags,
	bool& bOutUsesNameBasedSetByCaller)
{
	OutRequiredTags.Reset();
	bOutUsesNameBasedSetByCaller = false;

	auto GatherMagnitude = [&OutRequiredTags, &bOutUsesNameBasedSetByCaller](const FGameplayEffectModifierMagnitude& Magnitude)
	{
		if (Magnitude.GetMagnitudeCalculationType() != EGameplayEffectMagnitudeCalculation::SetByCaller)
		{
			return;
		}

		const FSetByCallerFloat& SetByCaller = Magnitude.GetSetByCallerFloat();
		if (SetByCaller.DataTag.IsValid())
		{
			OutRequiredTags.AddTag(SetByCaller.DataTag);
		}
		else
		{
			bOutUsesNameBasedSetByCaller = true;
		}
	};

	for (const FGameplayModifierInfo& Modifier : Effect.Modifiers)
	{
		GatherMagnitude(Modifier.ModifierMagnitude);
	}
	if (Effect.DurationPolicy == EGameplayEffectDurationType::HasDuration)
	{
		GatherMagnitude(Effect.DurationMagnitude);
	}
	for (const FGameplayEffectExecutionDefinition& Execution : Effect.Executions)
	{
		for (const FGameplayEffectExecutionScopedModifierInfo& Modifier : Execution.CalculationModifiers)
		{
			GatherMagnitude(Modifier.ModifierMagnitude);
		}
	}
}

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_Consumable::ValidateFragment(
	const UTerItemDefinition& OwnerDefinition,
	FDataValidationContext& Context) const
{
	EDataValidationResult Result = EDataValidationResult::Valid;
	if (!OwnerDefinition.ItemCategory.MatchesTagExact(TerItemTags::Category_Consumable))
	{
		Context.AddError(LOCTEXT("WrongCategory", "Consumable Fragment requires ItemCategory Ter.Item.Category.Consumable."));
		Result = EDataValidationResult::Invalid;
	}
	if (Effects.IsEmpty())
	{
		Context.AddError(LOCTEXT("MissingEffects", "Consumable Fragment must contain at least one gameplay effect."));
		Result = EDataValidationResult::Invalid;
	}
	for (int32 EffectIndex = 0; EffectIndex < Effects.Num(); ++EffectIndex)
	{
		const FTerConsumableEffectEntry& Entry = Effects[EffectIndex];
		if (!Entry.EffectClass)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingEffectClass", "Consumable effect {0} must specify an EffectClass."),
				FText::AsNumber(EffectIndex)));
			Result = EDataValidationResult::Invalid;
			continue;
		}

		for (const TPair<FGameplayTag, float>& Pair : Entry.SetByCallerMagnitudes)
		{
			if (!Pair.Key.IsValid() || !FMath::IsFinite(Pair.Value))
			{
				Context.AddError(FText::Format(
					LOCTEXT("InvalidSetByCaller", "Consumable effect {0} has an invalid SetByCaller tag or non-finite value."),
					FText::AsNumber(EffectIndex)));
				Result = EDataValidationResult::Invalid;
			}
		}

		const UGameplayEffect* Effect = Entry.EffectClass->GetDefaultObject<UGameplayEffect>();
		FGameplayTagContainer RequiredTags;
		bool bUsesNameBasedSetByCaller = false;
		FTerConsumableEffectEntry::GatherRequiredSetByCallerTags(*Effect, RequiredTags, bUsesNameBasedSetByCaller);
		if (bUsesNameBasedSetByCaller)
		{
			Context.AddError(FText::Format(
				LOCTEXT("UnsupportedSetByCallerName", "Consumable effect {0} uses a name-based SetByCaller magnitude; consumables require GameplayTag keys."),
				FText::AsNumber(EffectIndex)));
			Result = EDataValidationResult::Invalid;
		}
		for (const FGameplayTag& RequiredTag : RequiredTags)
		{
			if (!Entry.SetByCallerMagnitudes.Contains(RequiredTag))
			{
				Context.AddError(FText::Format(
					LOCTEXT("MissingRequiredSetByCaller", "Consumable effect {0} is missing required SetByCaller tag {1}."),
					FText::AsNumber(EffectIndex), FText::FromString(RequiredTag.ToString())));
				Result = EDataValidationResult::Invalid;
			}
		}
	}
	if (ConsumeCount < 1)
	{
		Context.AddError(LOCTEXT("InvalidConsumeCount", "Consumable Fragment ConsumeCount must be at least 1."));
		Result = EDataValidationResult::Invalid;
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
