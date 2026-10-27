#include "Items/TerItemActionDispatcher.h"

#include "AbilitySystemComponent.h"
#include "GameFramework/PlayerController.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Player/TerPlayerState.h"
#include "Player/Component/TerInventoryManagerComponent.h"

int32 TerItemActionDispatcher::SendActionEvent(UAbilitySystemComponent* AbilitySystem, FGameplayTag ActionTag,
	UTerItemInstance* ItemInstance, AActor* Instigator)
{
	ATerPlayerState* PlayerState = AbilitySystem ? Cast<ATerPlayerState>(AbilitySystem->GetOwnerActor()) : nullptr;
	const UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	if (!PlayerState || !PlayerState->HasAuthority() || !IsValid(ItemInstance) || !Inventory || !Inventory->ContainsItem(ItemInstance) ||
		!ActionTag.MatchesTag(TerItemTags::Action) || ActionTag.MatchesTag(TerItemTags::Action_UI))
	{
		return 0;
	}

	FGameplayEventData Payload;
	Payload.EventTag = ActionTag;
	Payload.Instigator = Instigator ? Instigator : AbilitySystem->GetAvatarActor();
	Payload.Target = PlayerState;
	Payload.OptionalObject = ItemInstance;
	return AbilitySystem->HandleGameplayEvent(ActionTag, &Payload);
}
