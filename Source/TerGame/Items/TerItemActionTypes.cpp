#include "Items/TerItemActionTypes.h"

FText FTerItemInfoContext::GetSlotDisplayName(FGameplayTag SlotType) const
{
	if (const FText* Name = SlotDisplayNames.Find(SlotType); Name && !Name->IsEmpty())
	{
		return *Name;
	}
	return FText::FromString(SlotType.ToString());
}
