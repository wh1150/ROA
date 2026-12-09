#include "World/Interaction/TerGateButtonActor.h"

#include "Interaction/Action/TerInteractionAction_SetActive.h"

ATerGateButtonActor::ATerGateButtonActor()
{
	// A default subobject is a public archetype, so placed buttons in other packages can instance it and still save.
	Actions.Add(CreateDefaultSubobject<UTerInteractionAction_SetActive>(TEXT("OpenAction")));
}
