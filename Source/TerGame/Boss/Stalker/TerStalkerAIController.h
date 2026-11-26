#pragma once

#include "Boss/TerBossAIController.h"
#include "TerStalkerAIController.generated.h"

// 스토커 전용: 다리 사이로 파고든 플레이어를 쫓아다니지 않는다.
// 패턴이 정해지지 않았을 때 타겟이 ChaseStartDistance 밖으로 나가야 추적(Approach)을 시작하고,
// 시작한 추적은 ChaseStopDistance까지 이어간다. 그 안에서의 이동은 고른 패턴(준비 접근/거리 조절)이 맡는다.
UCLASS(Blueprintable)
class TERGAME_API AStalkerAIController : public ABossAIController
{
	GENERATED_BODY()

public:
	virtual float GetSpacingDistance(float Margin) const override;

	// 다리 끝(약 7.4m) + 1m. 이 밖으로 나가면 추적을 시작한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker", meta=(ClampMin="0", Units="cm"))
	float ChaseStartDistance = 850.0f;

	// 추적을 시작한 뒤 이 거리까지 다가가면 멈춘다. 시작 거리보다 짧게 두어 경계에서 켜졌다 꺼지지 않게 한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stalker", meta=(ClampMin="0", Units="cm"))
	float ChaseStopDistance = 750.0f;
};
