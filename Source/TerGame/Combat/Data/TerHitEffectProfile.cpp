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

float UTerHitEffectProfile::GetEffectScale(const ETerAttackType AttackType) const
{
	switch (AttackType)
	{
	case ETerAttackType::Weak:
		return FMath::Max(0.01f, WeakEffectScale);
	case ETerAttackType::Burst:
		return FMath::Max(0.01f, BurstEffectScale);
	default:
		return 1.0f;
	}
}

UNiagaraSystem* UTerHitEffectProfile::GetTaggedEffect(const FGameplayTag& AttackTag) const
{
	const TObjectPtr<UNiagaraSystem>* Effect = AttackTag.IsValid() ? ByAttackTag.Find(AttackTag) : nullptr;
	return Effect ? Effect->Get() : nullptr;
}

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
