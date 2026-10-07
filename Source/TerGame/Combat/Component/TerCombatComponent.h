#pragma once

#include "Components/ActorComponent.h"
#include "TerCombatComponent.generated.h"

/** Coordinates combat reactions and character combat state. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCombatComponent : public UActorComponent
{
	GENERATED_BODY()
};
