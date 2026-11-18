#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_PlayerComboTransition.generated.h"

UCLASS(meta=(DisplayName="Ter Combo Transition"))
class TERGAME_API UTerAnimNotify_PlayerComboTransition : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_PlayerComboTransition();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
