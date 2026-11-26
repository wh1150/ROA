#pragma once

#include "Boss/Stalker/TerStalkerLegStabAbility.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TerStalkerJumpTurnAbility.generated.h"

// 스토커 다리 찍기 + 회전 도약(리포지션 공격, user 2026-11-18). 앞 구간은 LegStab 그대로(타겟에 가장 가까운 다리를
// 골라 추적 -> 찍기 판정), 다리를 뽑는 반동으로 낮게 도약하며 몸을 돌림 -> 타겟을 마주 보고 착지 -> 짧은 회복.
// 이륙(Prepare.LiftOff) 때 공격 다리를 놓아 주고(도약 애니메이션이 모든 다리를 쥔다), 이동과 회전은 루트 모션이 그리고,
// Prepare.LiftOff부터 AirTime 동안만 이 GA가 실제 타겟 위치에 맞춰 늘이거나 줄인다:
//  - 수평: 애니메이션이 그린 방향은 그대로, 착지점이 타겟에서 LandingDistance 떨어지도록 거리만 바꾼다.
//  - 회전: 착지했을 때 타겟을 정면으로 보도록 공중 회전량을 바꾼다.
// AttackMontage는 타겟이 왼쪽(왼쪽으로 돈다), RightTargetMontage는 오른쪽일 때 재생한다(크런치 RearSweep과 같은 규칙).
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerJumpTurnAbility : public UStalkerLegStabAbility
{
	GENERATED_BODY()

public:
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	// AI 컨트롤러가 패턴 중 매 틱 부른다. 애니메이션 공중 구간이 끝나면 내려놓는다.
	virtual void UpdateWindupApproach(float DeltaSeconds) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|JumpTurn")
	TObjectPtr<UAnimMontage> RightTargetMontage;

	// 이륙(Prepare.LiftOff)부터 착지까지 몽타주 시간. 애니메이션 공중 구간과 같아야 한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|JumpTurn", meta=(ClampMin="0.1", Units="s"))
	float AirTime = 0.6f;

	// 착지했을 때 타겟과의 거리.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|JumpTurn", meta=(ClampMin="0", Units="cm"))
	float LandingDistance = 600.0f;

	// 애니메이션 비행 거리에 곱할 수 있는 한계(최소, 최대).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|JumpTurn")
	FVector2D DistanceScaleRange = FVector2D(0.5f, 1.6f);

	// 애니메이션 공중 회전량에 곱할 수 있는 한계(최소, 최대).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|JumpTurn")
	FVector2D YawScaleRange = FVector2D(0.5f, 1.4f);

protected:
	virtual UAnimMontage* SelectAttackMontage(float TargetAngle) const override;
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;

private:
	void LiftOff();
	void Land();
	// 이륙 뒤 애니메이션 누적 루트 이동/회전을 늘이고 줄인 목표 자세로 이번 틱 이동량을 만든다(프레임 속도에 무관).
	FTransform FlightRootMotion(const FTransform& RootMotion, UCharacterMovementComponent* Movement, float DeltaSeconds);
	FOnProcessRootMotion PreviousRootMotionPostConvert;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> FlightMontage;

	bool bAirborne = false;
	float LiftOffTime = 0.0f;
	FVector JumpStart = FVector::ZeroVector;
	float StartYaw = 0.0f;
	// 이륙 순간 메쉬 변환(애니메이션 누적 이동을 월드로 바꾼다).
	FTransform LiftOffMeshTransform = FTransform::Identity;
	float DistanceScale = 1.0f;
	float YawScale = 1.0f;
};
