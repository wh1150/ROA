#include "Boss/Stalker/TerStalkerAIController.h"

float AStalkerAIController::GetSpacingDistance(float Margin) const
{
	// 예약된 패턴의 거리 준비와 너무 가까울 때 물러나기는 공통 규칙을 따른다.
	if (PendingPattern || GetBackOffDistance() > 0.0f) { return Super::GetSpacingDistance(Margin); }
	// 추적 중이면 정지 거리까지, 아니면 시작 거리 밖에서만 추적한다.
	const float Distance = DesiredAction == EBossAction::Approach ? ChaseStopDistance : ChaseStartDistance;
	return FMath::Max(0.0f, Distance - Margin);
}
