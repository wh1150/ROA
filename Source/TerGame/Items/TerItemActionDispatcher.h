#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

class UTerItemInstance;
class UAbilitySystemComponent;

namespace TerItemActionDispatcher
{
	/** Authority-only non-UI GameplayEvent dispatch for an inventory-owned item. */
	TERGAME_API int32 SendActionEvent(UAbilitySystemComponent* AbilitySystem, FGameplayTag ActionTag,
		UTerItemInstance* ItemInstance, AActor* Instigator = nullptr);

}
