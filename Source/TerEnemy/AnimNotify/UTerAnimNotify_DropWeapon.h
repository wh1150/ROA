#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "UTerAnimNotify_DropWeapon.generated.h"

UCLASS()
class TERENEMY_API UUTerAnimNotify_DropWeapon : public UAnimNotify {
	GENERATED_BODY()
	
public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
