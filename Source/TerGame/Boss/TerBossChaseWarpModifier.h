#pragma once

#include "RootMotionModifier.h"
#include "TerBossChaseWarpModifier.generated.h"

// 달려드는 구간용 Warp. 남은 수평 Root Motion을 타겟까지의 수평 거리에 맞게 늘리거나 줄이되,
// 발 미끄러짐이 커지지 않도록 배율을 Min/MaxScale로 제한한다. 수직 이동은 애니메이션 그대로 둔다.
UCLASS(meta=(DisplayName="Boss Chase Warp"))
class TERGAME_API UBossChaseWarpModifier : public URootMotionModifier_Warp
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Config", meta=(ClampMin="0"))
	float MinScale = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Config", meta=(ClampMin="0"))
	float MaxScale = 1.5f;

	static float ComputeScale(float RemainingDistance, float TargetDistance, float MinScale, float MaxScale);
	virtual FTransform ProcessRootMotion(const FTransform& InRootMotion, float DeltaSeconds) override;
};
