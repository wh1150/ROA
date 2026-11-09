#include "World/Event/TerEventAction_StartEvent.h"

#include "GameFramework/Pawn.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventTrigger.h"

bool UTerEventAction_StartEvent::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	AActor* HostActor = EventHost.Get();
	if (!HostActor)
	{
		HostActor = Context.Trigger.Get();
	}

	UTerEventHostComponent* Host = UTerEventHostComponent::FindHostComponent(HostActor);
	if (!Host)
	{
		UE_LOG(LogTer, Warning, TEXT("Start Event Host %s: '%s' has no event host component."),
			*GetPathName(), *GetNameSafe(HostActor));
		return false;
	}

	return Host->GetWorld() == Context.World && Host->StartEvent(Context.PlayerPawn);
}
