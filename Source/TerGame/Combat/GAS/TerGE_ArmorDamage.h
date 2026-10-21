#pragma once

#include "GameplayEffect.h"
#include "TerGE_ArmorDamage.generated.h"

/** Data-only spec carrying guard-adjusted damage before armor mitigation. Never changes Health. */
UCLASS()
class TERGAME_API UTerGE_ArmorDamage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGE_ArmorDamage();

	static FGameplayEffectSpec MakeDamageSpec(float Damage, const FGameplayEffectContextHandle& Context);
	static float GetDamage(const FGameplayEffectSpec& Spec);
};
