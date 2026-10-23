#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_StartChargeLoop.generated.h"

UCLASS()
class TERENEMY_API UTerAnimNotify_StartChargeLoop : public UAnimNotify {
	GENERATED_BODY()
	
public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference);
};
