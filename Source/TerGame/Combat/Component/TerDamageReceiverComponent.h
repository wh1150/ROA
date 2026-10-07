#pragma once

#include "Components/ActorComponent.h"
#include "TerDamageReceiverComponent.generated.h"

/** Receives and resolves incoming combat damage. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerDamageReceiverComponent : public UActorComponent
{
	GENERATED_BODY()
};
