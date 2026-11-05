#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_CanDash.generated.h"

UCLASS(meta=(DisplayName="Ter Can Dash Window"))
class TERGAME_API UTerAnimNotifyState_CanDash : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_CanDash();

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
