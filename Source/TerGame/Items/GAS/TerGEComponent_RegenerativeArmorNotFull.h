#pragma once

#include "GameplayEffectComponent.h"
#include "TerGEComponent_RegenerativeArmorNotFull.generated.h"

/** Blocks the effect while the target's shield is full, so recovery effects and their cues skip. */
UCLASS(DisplayName="Ter: Regenerative Armor Not Full")
class TERGAME_API UTerGEComponent_RegenerativeArmorNotFull : public UGameplayEffectComponent
{
	GENERATED_BODY()

public:
	virtual bool CanGameplayEffectApply(const FActiveGameplayEffectsContainer& ActiveGEContainer,
		const FGameplayEffectSpec& GESpec) const override;
};
