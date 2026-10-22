#include "Items/TerItemActionDisplayData.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

FTerItemActionDisplayEntry UTerItemActionDisplayData::GetActionDisplay(FGameplayTag ActionTag) const
{
	if (const FTerItemActionDisplayEntry* Entry = Actions.Find(ActionTag); Entry && !Entry->DisplayName.IsEmpty())
	{
		return *Entry;
	}
	FTerItemActionDisplayEntry Fallback;
	if (const FTerItemActionDisplayEntry* Entry = Actions.Find(ActionTag))
	{
		Fallback.SortOrder = Entry->SortOrder;
	}
	Fallback.DisplayName = FText::FromString(ActionTag.ToString());
	return Fallback;
}

#if WITH_EDITOR
EDataValidationResult UTerItemActionDisplayData::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	for (const auto& Pair : Actions)
	{
		if (Pair.Value.DisplayName.IsEmpty())
		{
			Context.AddWarning(FText::FromString(FString::Printf(TEXT("Action display data '%s' has no display name for '%s'; tag text will be displayed."),
				*GetName(), *Pair.Key.ToString())));
		}
	}
	return Result;
}
#endif
