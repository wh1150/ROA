#pragma once

#include "AnimNotify_PlayNiagaraEffect.h"
#include "TerAnimNotify_PlayerChargeNiagara.generated.h"

UCLASS(meta=(DisplayName="Ter Charge Niagara"))
class TERGAME_API UTerAnimNotify_PlayerChargeNiagara : public UAnimNotify_PlayNiagaraEffect
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

protected:
	virtual UFXSystemComponent* SpawnEffect(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation) override;
};
