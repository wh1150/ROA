#pragma once
#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_ReleaseChargedSheath.generated.h"

UCLASS(meta=(DisplayName="Ter Release Charged Sheath"))
class TERGAME_API UTerAnimNotify_ReleaseChargedSheath : public UAnimNotify
{
	GENERATED_BODY()
public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
