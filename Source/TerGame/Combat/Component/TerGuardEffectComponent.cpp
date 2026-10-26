#include "Combat/Component/TerGuardEffectComponent.h"

#include "NiagaraFunctionLibrary.h"

void UTerGuardEffectComponent::PlayGuardEffect(const bool bPerfectGuard, const FRotator& FacingRotation)
{
	PlayEffect(bPerfectGuard ? PerfectGuardEffect.Get() : GuardHitEffect.Get(), FacingRotation);
}

void UTerGuardEffectComponent::PlayGuardBreakEffect(const FRotator& FacingRotation)
{
	PlayEffect(GuardBreakEffect.Get(), FacingRotation);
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
