#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_CanMove.generated.h"

UCLASS(meta=(DisplayName="Ter Can Move"))
class TERGAME_API UTerAnimNotify_CanMove : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_CanMove();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
