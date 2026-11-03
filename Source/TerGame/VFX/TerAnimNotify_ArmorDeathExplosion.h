#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_ArmorDeathExplosion.generated.h"

UCLASS(meta=(DisplayName="Armored Walker Explosion"))
class TERGAME_API UTerAnimNotify_ArmorDeathExplosion : public UAnimNotify
{
	GENERATED_BODY()
public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
