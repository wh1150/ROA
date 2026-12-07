#include "Combat/Component/TerGuardEffectComponent.h"

#include "NiagaraFunctionLibrary.h"
#include "Player/Combat/Data/TerGuardMotionData.h"

void UTerGuardEffectComponent::PlayGuardEffect(const UTerGuardMotionData* GuardMotion, const bool bPerfectGuard,
	const FRotator& FacingRotation, const bool bMovingParryAttack, const bool bRangedParryAttack)
{
	if (!GuardMotion)
	{
		return;
	}
	UNiagaraSystem* Effect = GuardMotion->GuardHitEffect.Get();
	if (bPerfectGuard)
	{
		Effect = bMovingParryAttack && GuardMotion->MovingPerfectGuardEffect
			? GuardMotion->MovingPerfectGuardEffect.Get() : GuardMotion->PerfectGuardEffect.Get();
		if (bRangedParryAttack && GuardMotion->RangedPerfectGuardEffect)
		{
			Effect = GuardMotion->RangedPerfectGuardEffect.Get();
		}
	}
	PlayEffect(Effect, FacingRotation);
}

void UTerGuardEffectComponent::PlayGuardBreakEffect(const UTerGuardMotionData* GuardMotion, const FRotator& FacingRotation)
{
	PlayEffect(GuardMotion ? GuardMotion->GuardBreakEffect.Get() : nullptr, FacingRotation);
}

void UTerGuardEffectComponent::PlayEffect(UNiagaraSystem* Effect, const FRotator& FacingRotation)
{
	if (!GetWorld() || !Effect)
	{
		return;
	}

	const FRotator EffectRotation = (FacingRotation.Quaternion() * EffectRotationOffset.Quaternion()).Rotator();
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Effect,
		GetComponentLocation(), EffectRotation, GetComponentScale(),
		true, true, ENCPoolMethod::AutoRelease);
}
