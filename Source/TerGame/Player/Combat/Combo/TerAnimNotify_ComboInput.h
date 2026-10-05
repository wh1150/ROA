#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_ComboInput.generated.h"

UCLASS(meta=(DisplayName="Ter Combo Input Window"))
class TERGAME_API UTerAnimNotify_ComboInput : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_ComboInput();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
