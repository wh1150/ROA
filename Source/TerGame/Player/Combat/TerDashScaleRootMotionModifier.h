#pragma once

#include "RootMotionModifier.h"
#include "TerDashScaleRootMotionModifier.generated.h"

/**
 * 플레이어 대쉬 거리에 비례하는 Scale 워핑(대쉬 공격용).
 * 적용 배율 = Scale × (DashSpeed × DashDistanceMultiplier ÷ ReferenceDashSpeed). 수평 이동에만 곱하고 수직 이동은 Scale만 적용한다.
 * 실제 대쉬 속도가 ReferenceDashSpeed와 같으면 기존 Scale 워핑과 같은 결과가 나온다.
 */
UCLASS(meta=(DisplayName="Ter Dash Distance Scale"))
class TERGAME_API UTerDashScaleRootMotionModifier : public URootMotionModifier_Scale
{
	GENERATED_BODY()

public:
	UTerDashScaleRootMotionModifier(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

	/** 이 대쉬 속도(DashSpeed × 대쉬 거리 배율)일 때 Scale을 그대로 적용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Config", meta=(ClampMin="1.0"))
	float ReferenceDashSpeed = 1200.f;

	virtual FTransform ProcessRootMotion(const FTransform& InRootMotion, float DeltaSeconds) override;

private:
	float GetDashDistanceRatio() const;
};
