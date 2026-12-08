#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_MinigunShoveImpact.generated.h"

/** AM_Minigun_Shove 에서 총이 닿는 프레임에 둔다. 이 시점에 밀치기 판정·충격파가 나간다. */
UCLASS()
class TERENEMY_API UTerAnimNotify_MinigunShoveImpact : public UAnimNotify {
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
