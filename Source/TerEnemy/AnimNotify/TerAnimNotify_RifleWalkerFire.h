#pragma once

#include "Sound/TerAnimNotify_Sound.h"
#include "TerAnimNotify_RifleWalkerFire.generated.h"

UCLASS(meta=(DisplayName="Ter Rifle Walker Fire"))
class TERENEMY_API UTerAnimNotify_RifleWalkerFire : public UTerAnimNotify_Sound
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
