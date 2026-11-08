#include "World/Event/TerEventAction_StartEvent.h"

#include "GameFramework/Pawn.h"
#include "World/Event/TerEventHost.h"

bool UTerEventAction_StartEvent::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	return IsValid(EventHost) && EventHost->GetWorld() == Context.World
		&& EventHost->StartEvent(Context.PlayerPawn);
}
