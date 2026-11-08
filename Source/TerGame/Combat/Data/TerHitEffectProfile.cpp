#include "Combat/Data/TerHitEffectProfile.h"

#include "NiagaraSystem.h"

const FTerHitVFXSettings* UTerHitEffectProfile::FindEffect(const FGameplayTag EffectTag) const
{
	if (EffectTag == TerCombatGameplayTags::VFX_Hit_None)
	{
		static const FTerHitVFXSettings NoEffect;
		return &NoEffect;
	}
	if (const FTerHitVFXSettings* Effect = Effects.Find(EffectTag))
	{
		return Effect;
	}
	return DefaultEffect.System ? &DefaultEffect : nullptr;
}
