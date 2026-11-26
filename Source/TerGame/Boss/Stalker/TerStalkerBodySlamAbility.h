#pragma once

#include "Boss/Stalker/TerStalkerAttackAbility.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TerStalkerBodySlamAbility.generated.h"

// 스토커 점프 바디슬램. 몽타주(루트 모션 없음)는 웅크림 -> 이륙 -> 공중 -> 몸통 착지 -> 회복을 담고,
// 이동은 이 GA가 한다: Prepare.LiftOff 이벤트에서 타겟 쪽 착지점을 정하고(MinJumpDistance~MaxJumpDistance,
// 타겟보다 LandShortOfTarget 앞), 몽타주 시간에 맞춰 AirTime 동안 캡슐을 옮긴다.
// 공중 궤적은 블렌더 미리보기와 같은 "중력 + 꼭대기 잠깐 머묾" 곡선(AirPower, ForwardEven)이다.
// 착지 판정은 AttackWindow.Begin에서 보스 중심 반지름 HitRadius 한 번.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerBodySlamAbility : public UStalkerAttackAbility
{
	GENERATED_BODY()

public:
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	// AI 컨트롤러가 패턴 중 매 틱 부른다. 공중이면 캡슐을 궤적대로 옮긴다.
	virtual void UpdateWindupApproach(float DeltaSeconds) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam", meta=(ClampMin="0", Units="cm"))
	float MinJumpDistance = 300.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam", meta=(ClampMin="0", Units="cm"))
	float MaxJumpDistance = 1400.0f;

	// 몸통 중심이 타겟보다 이만큼 앞에 떨어진다(타겟이 몸통 아래에 깔리게).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam", meta=(ClampMin="0", Units="cm"))
	float LandShortOfTarget = 150.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam", meta=(ClampMin="0", Units="cm"))
	float JumpHeight = 375.0f;

	// 이륙(Prepare.LiftOff)부터 착지까지 몽타주 시간. 애니메이션 공중 구간(42~72프레임)과 같아야 한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam", meta=(ClampMin="0.1", Units="s"))
	float AirTime = 1.0f;

	// 높이 = H * (1 - |2u-1|^AirPower). 2면 포물선, 클수록 꼭대기에서 오래 머문다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam", meta=(ClampMin="1"))
	float AirPower = 2.4f;

	// 수평 이동 중 일정한 속도로 가는 몫(나머지는 높이와 같은 곡선으로 꼭대기에서 느려진다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam", meta=(ClampMin="0", ClampMax="1"))
	float ForwardEven = 0.4f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam", meta=(ClampMin="1", Units="cm"))
	float HitRadius = 650.0f;

	// 판정 원 중심을 보스 정면으로 이만큼 옮긴다(덮치기: 집게가 박히는 자리). 0이면 몸 중심.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam", meta=(Units="cm"))
	float HitForwardOffset = 0.0f;

	// 켜면 공중 궤적을 애니메이션 루트 모션(높이, 타이밍)으로 그리고, GA는 수평 거리만 타겟에 맞게 늘리거나 줄인다
	// (크런치 점프의 Jump Warp와 같은 방식). 이륙~AirTime 구간만 Flying으로 루트 모션을 따른다.
	// 끄면 AirCurve/JumpHeight로 캡슐을 직접 옮긴다(루트 모션 없는 몽타주).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam")
	bool bFlightFromRootMotion = false;

	// 착지(AttackWindow.Begin) 때 HitRadius 원 판정을 한 번 낸다. 몽타주의 AI Attack Trace로 때리면 끈다(이중 타격 방지).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam")
	bool bApplyLandingSphereHit = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam")
	bool bHitCanBeGuarded = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam", meta=(Categories="Ter.Attack"))
	FGameplayTag HitAttackTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BodySlam|Debug")
	bool bShowDebug = false;

protected:
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;

private:
	void LiftOff();
	void Land();
	void ApplyHit();
	// 0~1 공중 진행도 -> (수평 진행 0~1, 높이 0~1)
	FVector2D AirCurve(float Alpha) const;
	// 루트 모션 비행: 월드로 바뀐 루트 이동의 수평 성분에 FlightHorizontalScale을 곱한다.
	FTransform ScaleFlightRootMotion(const FTransform& RootMotion, UCharacterMovementComponent* Movement, float DeltaSeconds);
	FOnProcessRootMotion PreviousRootMotionPostConvert;
	float FlightHorizontalScale = 1.0f;

	bool bAirborne = false;
	float LiftOffTime = 0.0f;       // 이륙한 몽타주 위치
	FVector JumpStart = FVector::ZeroVector;
	FVector JumpLanding = FVector::ZeroVector;
};
