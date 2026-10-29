#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_CameraDistortion.generated.h"

UCLASS(meta=(DisplayName="Ter Camera Distortion"))
class TERGAME_API UTerAnimNotify_CameraDistortion : public UAnimNotify
{
	GENERATED_BODY()

public:
	// --- 발동 타이밍만 담당한다. 공통 외형은 카메라 효과 데이터 에셋에서 설정한다.
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
