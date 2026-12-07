#pragma once

#include "AnimNotifyState_TimedNiagaraEffect.h"
#include "TerAnimNotifyState_ElixirBottle.generated.h"

/** Attach the drinking prop to the rendered body rather than the hidden animation driver. */
UCLASS(meta=(DisplayName="Ter Elixir Bottle"))
class TERGAME_API UTerAnimNotifyState_ElixirBottle : public UAnimNotifyState_TimedNiagaraEffect
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

private:
	USkeletalMeshComponent* ResolveBody(USkeletalMeshComponent* MeshComp) const;
};
