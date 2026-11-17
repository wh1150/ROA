#pragma once

#include "Boss/Stalker/TerStalkerAttackAbility.h"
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

	bool bAirborne = false;
	float LiftOffTime = 0.0f;       // 이륙한 몽타주 위치
	FVector JumpStart = FVector::ZeroVector;
	FVector JumpLanding = FVector::ZeroVector;
};
