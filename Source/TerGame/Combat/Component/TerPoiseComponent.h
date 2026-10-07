#pragma once

#include "Components/ActorComponent.h"
#include "TerPoiseComponent.generated.h"

/** Owns poise damage, recovery, and break state. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPoiseComponent : public UActorComponent
{
	GENERATED_BODY()
};
