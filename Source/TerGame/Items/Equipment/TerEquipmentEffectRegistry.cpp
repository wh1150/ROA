#include "Items/Equipment/TerEquipmentEffectRegistry.h"

#include "GameplayEffect.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerEquipmentEffectRegistry)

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
		if (!ResolveEffect(Pair.Key, Error))
		{
			Context.AddError(FText::FromString(Error));
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result;
}
#endif
