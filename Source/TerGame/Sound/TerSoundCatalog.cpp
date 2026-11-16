#include "Sound/TerSoundCatalog.h"

#include "Sound/SoundBase.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSoundCatalog)

void UTerSoundCatalog::CollectSoundPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	for (const auto& Pair : Sounds)
	{
		OutPaths.AddUnique(FSoftObjectPath(Pair.Value.Get()));
	}
}

#if WITH_EDITOR
EDataValidationResult UTerSoundCatalog::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	if (Sounds.IsEmpty())
	{
		Context.AddError(NSLOCTEXT("TerSound", "EmptyCatalog", "A sound catalog must contain at least one sound."));
		Result = EDataValidationResult::Invalid;
	}
	for (const auto& Pair : Sounds)
	{
		if (!Pair.Key.IsValid() || !IsValid(Pair.Value.Get()))
		{
			Context.AddError(FText::Format(NSLOCTEXT("TerSound", "InvalidCatalogEntry",
				"Sound catalog '{0}' has an invalid tag or null sound for '{1}'."),
				FText::FromString(GetName()), FText::FromName(Pair.Key.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
	}
	for (const auto& Pair : FoleyEventTags)
	{
		if (!Pair.Key.IsValid() || !Pair.Value.IsValid() || !Sounds.Contains(Pair.Value))
		{
			Context.AddError(FText::Format(NSLOCTEXT("TerSound", "InvalidFoleyBinding",
				"Foley event '{0}' must map to a valid sound tag present in Sounds."),
				FText::FromName(Pair.Key.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result;
}
#endif
