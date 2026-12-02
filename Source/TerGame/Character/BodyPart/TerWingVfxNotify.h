#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "TerWingVfxNotify.generated.h"

/**
 * 날개 VFX 노티파이(사용자 2026-12-02). VFX 태그의 효과를 날개 블레이드(Wing Fx Point)마다 만든다.
 * 효과는 MotionData의 Vfx 표에서 고르고, 몽타주 안에서 쓰면 그 몽타주가 끝나거나 끊길 때 함께 꺼진다.
 * 몽타주가 아닌 클립에서는 꺼 줄 곳이 없으므로 1회성 효과만 쓴다. 날개 액터가 없는 미리보기에서는 아무것도 하지 않는다.
 */
UCLASS(meta=(DisplayName="Ter Wing VFX"))
class TERGAME_API UTerWingVfxNotify : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(Categories="Ter.BodyParts.Wing.VFX", ToolTip="재생할 날개 VFX 태그입니다(MotionData Vfx 표에서 효과를 찾음)."))
	FGameplayTag VfxTag;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
