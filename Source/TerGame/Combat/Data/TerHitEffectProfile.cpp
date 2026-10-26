#include "Combat/Data/TerHitEffectProfile.h"

#include "NiagaraSystem.h"

UNiagaraSystem* UTerHitEffectProfile::GetEffect(const ETerAttackType AttackType) const
{
	switch (AttackType)
	{
	case ETerAttackType::Weak:
		return WeakEffect;
	case ETerAttackType::Strong:
		return StrongEffect;
	case ETerAttackType::Burst:
		return BurstEffect;
	default:
		return nullptr;
	}
}
