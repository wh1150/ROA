#include "World/Event/TerEventAction_SetActive.h"

#include "GameFramework/Actor.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventActivatable.h"

bool UTerEventAction_SetActive::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	bool bSucceeded = true;
	for (AActor* Target : Targets)
	{
		if (!IsValid(Target) || Target->IsActorBeingDestroyed()
			|| Target->GetWorld() != Context.World
			|| !Target->GetClass()->ImplementsInterface(UTerEventActivatable::StaticClass()))
		{
			UE_LOG(LogTer, Warning, TEXT("Event action %s: target %s is invalid, in another World, or does not implement TerEventActivatable; skipping."),
				*GetPathName(), *GetPathNameSafe(Target));
			bSucceeded = false;
			continue;
		}

		ITerEventActivatable::Execute_SetEventActive(Target, bActive, false);
	}

	return bSucceeded;
}
