#include "VFX/Hit/TerAttackVFXProfile.h"

const FTerHitVFXEntry* UTerAttackVFXProfile::ResolveEffect(FGameplayTag EffectTag,
	const UTerAttackVFXProfile* DefaultProfile, const UTerAttackVFXProfile* OverrideProfile)
{
	const UTerAttackVFXProfile* Profile = OverrideProfile ? OverrideProfile : DefaultProfile;
	if (Profile)
	{
		if (const FTerHitVFXEntry* Effect = Profile->Effects.Find(EffectTag))
		{
			return Effect;
		}
		if (Profile->DefaultEffect.HasEffects())
		{
			return &Profile->DefaultEffect;
		}
	}
	if (OverrideProfile && DefaultProfile && DefaultProfile->DefaultEffect.HasEffects())
	{
		return &DefaultProfile->DefaultEffect;
	}
	return nullptr;
}
