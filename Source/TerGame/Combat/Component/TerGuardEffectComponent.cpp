#include "Combat/Component/TerGuardEffectComponent.h"

#include "NiagaraFunctionLibrary.h"

void UTerGuardEffectComponent::PlayGuardEffect(const bool bPerfectGuard, const FRotator& FacingRotation)
{
	UNiagaraSystem* Effect = bPerfectGuard ? PerfectGuardEffect.Get() : GuardHitEffect.Get();
	if (!Effect || !GetWorld())
	{
		return;
	}

	const FRotator EffectRotation = (FacingRotation.Quaternion() * EffectRotationOffset.Quaternion()).Rotator();
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Effect,
		GetComponentLocation(), EffectRotation, GetComponentScale());
}
