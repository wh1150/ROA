#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_ComboTransition.generated.h"

UCLASS(meta=(DisplayName="Ter Combo Transition"))
class TERGAME_API UTerAnimNotify_ComboTransition : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_ComboTransition();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
