// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "TerGameplayAbility.generated.h"

/**
 * Ter-owned base Gameplay Ability.
 *
 * Gameplay Effects remain native UGameplayEffect classes or Blueprint
 * subclasses; this class only defines the Ter ability policy surface.
 */
UCLASS(Abstract)
class TERGAME_API UTerGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility();
};
