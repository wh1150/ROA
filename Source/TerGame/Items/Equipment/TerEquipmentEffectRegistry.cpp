#include "Items/Equipment/TerEquipmentEffectRegistry.h"

#include "GameplayEffect.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerEquipmentEffectRegistry)

FText FTerEquipmentEffectRegistration::FormatValue(const float Value) const
{
	if (ValueFormat == ETerEquipmentValueFormat::Default) return FText::AsNumber(Value);
	FNumberFormattingOptions Options;
	Options.MinimumFractionalDigits = Options.MaximumFractionalDigits =
		ValueFormat == ETerEquipmentValueFormat::Integer ? 0 : FMath::Clamp(FractionalDigits, 0, 9);
	return ValueFormat == ETerEquipmentValueFormat::Percent
		? FText::AsPercent(Value, &Options) : FText::AsNumber(Value, &Options);
}

const FTerEquipmentEffectRegistration* UTerEquipmentEffectRegistry::ResolveEffect(
	const FGameplayTag EffectTag, FString& OutError) const
{
	const FTerEquipmentEffectRegistration* Entry = Effects.Find(EffectTag);
	if (!EffectTag.IsValid() || !Entry || !Entry->EffectClass ||
		Entry->EffectClass->HasAnyClassFlags(CLASS_Abstract) || !Entry->SetByCallerTag.IsValid())
	{
		OutError = FString::Printf(TEXT("Equipment registry '%s' has no valid GE/SetByCaller registration for '%s'."),
			*GetName(), *EffectTag.ToString());
		return nullptr;
	}
	return Entry;
}

FText UTerEquipmentEffectRegistry::GetEffectDisplayName(const FGameplayTag EffectTag) const
{
	const FTerEquipmentEffectRegistration* Entry = Effects.Find(EffectTag);
	return Entry && !Entry->DisplayName.IsEmpty() ? Entry->DisplayName : FText::FromString(EffectTag.ToString());
}

#if WITH_EDITOR
EDataValidationResult UTerEquipmentEffectRegistry::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	for (const auto& Pair : Effects)
	{
		if (Pair.Value.DisplayName.IsEmpty())
		{
			Context.AddWarning(FText::FromString(FString::Printf(TEXT("Equipment effect '%s' has no display name; tag text will be displayed."), *Pair.Key.ToString())));
		}
		FString Error;
		if (Pair.Value.FractionalDigits < 0 || Pair.Value.FractionalDigits > 9)
		{
			Context.AddWarning(FText::FromString(TEXT("Equipment value fractional digits must be 0..9; display clamps this range.")));
		}
		if (!ResolveEffect(Pair.Key, Error))
		{
			Context.AddError(FText::FromString(Error));
			Result = EDataValidationResult::Invalid;
		}
	}
	for (const auto& Pair : EventDisplayNames)
	{
		if (!Pair.Key.IsValid() || Pair.Value.IsEmpty())
		{
			Context.AddWarning(FText::FromString(TEXT("Equipment event display names require a valid tag and nonempty text.")));
		}
	}
	return Result;
}
#endif
