#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_PlayerCanDash.generated.h"

UCLASS(meta=(DisplayName="Ter Can Dash"))
class TERGAME_API UTerAnimNotify_PlayerCanDash : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_PlayerCanDash();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
