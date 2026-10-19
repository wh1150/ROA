#include "Items/TerItemActionTypes.h"

#include "TerLogChannels.h"

FText FTerItemInfoContext::GetSlotDisplayName(FGameplayTag SlotType) const
{
	if (const FText* Name = SlotDisplayNames.Find(SlotType); Name && !Name->IsEmpty())
	{
		return *Name;
	}
	UE_LOG(LogTer, Warning, TEXT("Item info context has no display name for equipment slot '%s'; using the tag name."), *SlotType.ToString());
	return FText::FromString(SlotType.ToString());
}
