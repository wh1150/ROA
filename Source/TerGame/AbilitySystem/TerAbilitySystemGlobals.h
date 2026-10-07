#pragma once

#include "AbilitySystemGlobals.h"
#include "TerAbilitySystemGlobals.generated.h"

/** Allocates Ter's project-wide gameplay effect context for every outgoing spec. */
UCLASS()
class TERGAME_API UTerAbilitySystemGlobals : public UAbilitySystemGlobals
{
	GENERATED_BODY()

public:
	virtual FGameplayEffectContext* AllocGameplayEffectContext() const override;
};
