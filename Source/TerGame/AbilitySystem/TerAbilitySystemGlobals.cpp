#include "AbilitySystem/TerAbilitySystemGlobals.h"

#include "Combat/GAS/TerGameplayEffectContext.h"

FGameplayEffectContext* UTerAbilitySystemGlobals::AllocGameplayEffectContext() const
{
	return new FTerGameplayEffectContext();
}
