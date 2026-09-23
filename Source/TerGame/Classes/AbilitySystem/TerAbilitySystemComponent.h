// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "TerAbilitySystemComponent.generated.h"

/**
 * Ter-owned Ability System Component.
 *
 * Ter's ability system implementation is intentionally not inherited here.
 * Project-specific ability initialization and set application will be layered
 * on this component as Ter gameplay systems are introduced.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()
};
