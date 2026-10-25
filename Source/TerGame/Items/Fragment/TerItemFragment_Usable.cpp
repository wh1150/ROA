#include "Items/Fragment/TerItemFragment_Usable.h"

#include "Items/TerItemTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_Usable)

void UTerItemFragment_Usable::GetProvidedActions(FGameplayTagContainer& OutActions) const
{
	Super::GetProvidedActions(OutActions);
	OutActions.AddTag(TerItemTags::Action_Use);
	OutActions.AddTag(TerItemTags::Action_UI_AssignQuickSlot);
}
