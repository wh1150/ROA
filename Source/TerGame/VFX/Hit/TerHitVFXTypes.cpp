#include "VFX/Hit/TerHitVFXTypes.h"

#include "VFX/Hit/TerAttackVFXProfile.h"

const FTerHitVFXEntry* FTerHitVFXRequest::ResolveEffect(const UTerAttackVFXProfile* FallbackProfile) const
{
	if (EffectTag == TerCombatGameplayTags::VFX_Hit_None)
	{
		static const FTerHitVFXEntry NoEffect;
		return &NoEffect;
	}
	if (Mode == ETerHitVFXMode::InlineOverride)
	{
		return &InlineEffect;
	}
	return UTerAttackVFXProfile::ResolveEffect(EffectTag,
		DefaultProfile ? DefaultProfile.Get() : FallbackProfile,
		Mode == ETerHitVFXMode::Preset ? OverrideProfile.Get() : nullptr);
}
