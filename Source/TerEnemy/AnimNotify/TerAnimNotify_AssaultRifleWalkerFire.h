#pragma once

#include "Sound/TerAnimNotify_Sound.h"
#include "TerAnimNotify_AssaultRifleWalkerFire.generated.h"

UCLASS(meta=(DisplayName="Ter Assault Rifle Walker Fire"))
class TERENEMY_API UTerAnimNotify_AssaultRifleWalkerFire : public UTerAnimNotify_Sound
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
