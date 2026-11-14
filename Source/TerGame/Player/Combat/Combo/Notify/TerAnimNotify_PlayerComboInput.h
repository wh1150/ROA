#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_PlayerComboInput.generated.h"

UCLASS(meta=(DisplayName="Ter Combo Input Window"))
class TERGAME_API UTerAnimNotify_PlayerComboInput : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_PlayerComboInput();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
