#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_CanDash.generated.h"

UCLASS(meta=(DisplayName="Ter Can Dash"))
class TERGAME_API UTerAnimNotify_CanDash : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_CanDash();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
