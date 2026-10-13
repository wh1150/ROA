#include "Items/TerItemActionDispatcher.h"

#include "AbilitySystemComponent.h"
#include "GameFramework/PlayerController.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Player/TerPlayerState.h"

int32 TerItemActionDispatcher::SendUseEvent(
	ATerPlayerState* PlayerState,
	APlayerController* Instigator,
	UTerItemInstance* ItemInstance)
{
	UAbilitySystemComponent* AbilitySystem = PlayerState ? PlayerState->GetAbilitySystemComponent() : nullptr;
	if (!PlayerState || !PlayerState->HasAuthority() || !IsValid(ItemInstance) || !AbilitySystem)
	{
		return 0;
	}

	FGameplayEventData Payload;
	Payload.EventTag = TerItemTags::Event_Use;
	Payload.Instigator = Instigator;
	Payload.Target = PlayerState;
	Payload.OptionalObject = ItemInstance;
	return AbilitySystem->HandleGameplayEvent(TerItemTags::Event_Use, &Payload);
}
