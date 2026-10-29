#pragma once

#include "AnimNotify_PlayNiagaraEffect.h"
#include "AnimNotifyState_TimedNiagaraEffect.h"
#include "TerCrunchFlameNotifies.generated.h"

/** Uses the usual Niagara lifetime/attachment, gated by Crunch's flame punch option and health. */
UCLASS(meta=(DisplayName="Crunch Flame Punch (Timed)"))
class TERGAME_API UTerAnimNotifyState_CrunchFlame : public UAnimNotifyState_TimedNiagaraEffect
{
	GENERATED_BODY()

protected:
	virtual UFXSystemComponent* SpawnEffect(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation) const override;
};

/** One-shot flame effects, including Pound's landing embers. */
UCLASS(meta=(DisplayName="Crunch Flame Punch (Burst)"))
class TERGAME_API UTerAnimNotify_CrunchFlame : public UAnimNotify_PlayNiagaraEffect
{
	GENERATED_BODY()

protected:
	virtual UFXSystemComponent* SpawnEffect(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation) override;
};
