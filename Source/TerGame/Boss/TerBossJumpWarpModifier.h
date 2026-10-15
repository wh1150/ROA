#pragma once

#include "RootMotionModifier.h"
#include "TerBossJumpWarpModifier.generated.h"

// 점프 공격용 Warp. 남은 수평 Root Motion을 타겟까지의 수평 거리에 맞게 균일하게 늘리거나 줄이고, 수직 이동은 애니메이션 그대로 둔다.
// Skew Warp는 체공 중 남은 이동 방향을 기준으로 기울여 늘리기 때문에 점프 궤적(높이, 상승/하강 이동 분배)이 거리마다 달라진다.
UCLASS(meta=(DisplayName="Boss Jump Warp"))
class TERGAME_API UBossJumpWarpModifier : public URootMotionModifier_Warp
{
	GENERATED_BODY()

public:
	static FVector WarpTranslation(const FVector& Delta, const FVector& Remaining, const FVector& ToTarget);
	virtual FTransform ProcessRootMotion(const FTransform& InRootMotion, float DeltaSeconds) override;
};
