#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_AttackRotation.generated.h"

UCLASS(meta=(DisplayName="Ter Attack Rotation Window"))
class TERGAME_API UTerAnimNotifyState_AttackRotation : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_AttackRotation();

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
