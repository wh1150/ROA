#include "Combat/Component/TerGuardEffectComponent.h"

#include "NiagaraFunctionLibrary.h"

void UTerGuardEffectComponent::PlayGuardEffect(const bool bPerfectGuard, const FRotator& FacingRotation)
{
	if (!GetWorld())
	{
		return;
	}

	if (UNiagaraSystem* Effect = bPerfectGuard ? PerfectGuardEffect.Get() : GuardHitEffect.Get())
	{
		const FRotator EffectRotation = (FacingRotation.Quaternion() * EffectRotationOffset.Quaternion()).Rotator();
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Effect,
			GetComponentLocation(), EffectRotation, GetComponentScale());
	}
}
