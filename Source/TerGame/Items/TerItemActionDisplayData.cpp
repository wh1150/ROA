#include "Items/TerItemActionDisplayData.h"

#include "TerLogChannels.h"

FTerItemActionDisplayEntry UTerItemActionDisplayData::GetActionDisplay(FGameplayTag ActionTag) const
{
	if (const FTerItemActionDisplayEntry* Entry = Actions.Find(ActionTag); Entry && !Entry->DisplayName.IsEmpty())
	{
		return *Entry;
	}
	UE_LOG(LogTer, Warning, TEXT("Action display data '%s' has no display name for '%s'."), *GetName(), *ActionTag.ToString());
	FTerItemActionDisplayEntry Fallback;
	if (const FTerItemActionDisplayEntry* Entry = Actions.Find(ActionTag))
	{
		Fallback.SortOrder = Entry->SortOrder;
	}
	Fallback.DisplayName = FText::FromString(ActionTag.ToString());
	return Fallback;
}
