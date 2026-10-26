#include "Items/Equipment/TerEquipmentActorRegistry.h"

#include "GameFramework/Actor.h"

TSubclassOf<AActor> UTerEquipmentActorRegistry::LoadActorClass(const FGameplayTag ActorTag) const
{
	const TSoftClassPtr<AActor>* ActorClass = ActorClasses.Find(ActorTag);
	return ActorClass ? ActorClass->LoadSynchronous() : nullptr;
}
