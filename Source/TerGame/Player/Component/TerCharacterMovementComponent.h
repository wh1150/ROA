#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "TerCharacterMovementComponent.generated.h"

/**
 * Ter extension point for character movement (state tag gates, custom movement modes).
 * Base speed stays owned by the GASP character Blueprint, which sets MaxWalkSpeed each tick.
 */
UCLASS()
class TERGAME_API UTerCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()
};
