#include "Items/TerConsumableEffectRegistry.h"

#include "GameplayEffect.h"
#include "Items/TerItemTags.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerConsumableEffectRegistry)

FText UTerConsumableEffectRegistry::GetEffectDisplayName(FGameplayTag EffectTag) const
{
	if (const FTerConsumableEffectRegistration* Entry = Effects.Find(EffectTag); Entry && !Entry->DisplayName.IsEmpty())
	{
		return Entry->DisplayName;
	}
	return FText::FromString(EffectTag.ToString());
}

void UTerConsumableEffectRegistry::GatherRequiredSetByCallerTags(
	const UGameplayEffect& Effect, FGameplayTagContainer& OutRequiredTags, bool& bOutUsesNameBasedSetByCaller)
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

const FTerConsumableEffectRegistration* UTerConsumableEffectRegistry::ResolveEffect(
	const FGameplayTag EffectTag, FString& OutError) const
{
	const FTerConsumableEffectRegistration* Entry = Effects.Find(EffectTag);
	if (!EffectTag.MatchesTag(TerItemTags::Effect) || EffectTag.MatchesTagExact(TerItemTags::Effect) ||
		!Entry || !Entry->EffectClass || !Entry->SetByCallerTag.IsValid())
	{
		OutError = FString::Printf(TEXT("Registry '%s' has no valid GE/SetByCaller registration for '%s'."),
			*GetName(), *EffectTag.ToString());
		return nullptr;
	}
	FGameplayTagContainer RequiredTags;
	bool bUsesNameBasedSetByCaller = false;
	GatherRequiredSetByCallerTags(*Entry->EffectClass->GetDefaultObject<UGameplayEffect>(), RequiredTags, bUsesNameBasedSetByCaller);
	if (bUsesNameBasedSetByCaller)
	{
		OutError = FString::Printf(TEXT("Effect '%s' uses unsupported name-based SetByCaller."), *EffectTag.ToString());
		return nullptr;
	}
	for (const FGameplayTag& RequiredTag : RequiredTags)
	{
		if (RequiredTag != Entry->SetByCallerTag)
		{
			OutError = FString::Printf(TEXT("Effect '%s' is missing required SetByCaller tag '%s'."),
				*EffectTag.ToString(), *RequiredTag.ToString());
			return nullptr;
		}
	}
	return Entry;
}

#if WITH_EDITOR
EDataValidationResult UTerConsumableEffectRegistry::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	for (const auto& Pair : Effects)
	{
		if (Pair.Value.DisplayName.IsEmpty())
		{
			Context.AddWarning(FText::FromString(FString::Printf(TEXT("Effect registry '%s' has no display name for '%s'; tag text will be displayed."),
				*GetName(), *Pair.Key.ToString())));
		}
		FString Error;
		if (!ResolveEffect(Pair.Key, Error))
		{
			Context.AddError(FText::FromString(Error));
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result;
}
#endif
