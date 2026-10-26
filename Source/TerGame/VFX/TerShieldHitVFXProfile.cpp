#include "VFX/TerShieldHitVFXProfile.h"

const FTerShieldHitVFXSettings& UTerShieldHitVFXProfile::GetSettings(const FGameplayTag& AttackTag,
	const ETerAttackType AttackType) const
{
	static const FTerShieldHitVFXSettings DefaultSettings;
	// Walk up the tag hierarchy so Ter.Attack.Crunch can cover every Crunch attack without its own entry.
	for (FGameplayTag Tag = AttackTag; Tag.IsValid(); Tag = Tag.RequestDirectParent())
	{
		if (const FTerShieldHitVFXSettings* Settings = ByAttackTag.Find(Tag))
		{
			return *Settings;
		}
	}
	// Tagged attacks are monster attacks; their AttackType is not meaningful.
	if (!AttackTag.IsValid())
	{
		if (const FTerShieldHitVFXSettings* Settings = ByAttackType.Find(AttackType))
		{
			return *Settings;
		}
	}
	return DefaultSettings;
}
