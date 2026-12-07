#pragma once

#include "Boss/Projectile/TerBossMissileActor.h"
#include "TerStalkerMissileActor.generated.h"

// 스토커 미사일. 크런치 미사일과 달리 착탄 경고를 먼저 띄운다: Arm으로 착탄점을 정해 경고를 보여 주고(미사일은 숨긴 채 대기),
// Fire로 그 지점을 향해 발사한다. 경고는 Arm부터 착탄까지 한 번에 차오른다. 비행/폭발/피해는 크런치 미사일과 같다.
UCLASS(Blueprintable)
class TERGAME_API AStalkerMissileActor : public ABossMissileActor
{
	GENERATED_BODY()

public:
	AStalkerMissileActor();
	virtual void Tick(float DeltaSeconds) override;

	// 착탄점(지면)과 법선을 정하고 경고를 띄운다. ExpectedLeadTime은 발사까지 예상 시간(경고 진행 속도의 기준).
	bool Arm(const FVector& InTargetLocation, const FVector& InGroundNormal, float ExpectedLeadTime);

	// Arm한 지점으로 LaunchTransform 위치에서 발사한다.
	bool Fire(const FTransform& LaunchTransform);

	bool IsArmed() const { return bArmed && !bIsFlying; }

private:
	void UpdateIndicatorProgress();

	FVector ArmedTarget = FVector::ZeroVector;
	FVector ArmedNormal = FVector::UpVector;
	float ArmElapsed = 0.0f;
	float ExpectedLead = 0.0f;
	float LeadAtFire = 0.0f;   // 발사 순간까지 실제로 기다린 시간
	float FlightElapsed = 0.0f;
	bool bArmed = false;
};
