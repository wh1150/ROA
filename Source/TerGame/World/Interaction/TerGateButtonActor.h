#pragma once

#include "Interaction/TerInteractableActor.h"
#include "TerGateButtonActor.generated.h"

/** Wall button whose native Set Event Active action opens the gates it targets (or that list it in their Buttons). */
UCLASS(Blueprintable)
class TERGAME_API ATerGateButtonActor : public ATerInteractableActor
{
	GENERATED_BODY()

public:
	ATerGateButtonActor();
};
