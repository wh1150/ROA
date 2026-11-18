#pragma once

#include "GameplayEffectCustomApplicationRequirement.h"
#include "TerGERequirement_RegenerativeArmorNotFull.generated.h"

/** Rejects shield recovery when the target's shield is already full. Use from a Custom Can Apply GE component. */
UCLASS()
class TERGAME_API UTerGERequirement_RegenerativeArmorNotFull : public UGameplayEffectCustomApplicationRequirement
{
	GENERATED_BODY()

public:
	virtual bool CanApplyGameplayEffect_Implementation(const UGameplayEffect* GameplayEffect,
		const FGameplayEffectSpec& Spec, UAbilitySystemComponent* ASC) const override;
};
