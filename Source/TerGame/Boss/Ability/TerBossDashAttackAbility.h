#pragma once

#include "Boss/Ability/TerBossAttackAbility.h"
#include "TerBossDashAttackAbility.generated.h"

class UCurveFloat;

// 인플레이스 돌진 공격: 고정 거리 돌진 후 착지 Notify에서 감속 슬라이드한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UBossDashAttackAbility : public UBossAttackAbility
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Dash", meta=(ClampMin="0"))
	float DashDistance = 2500.0f;

	// 돌진 시간은 거리 / 속도. 몽타주의 공중 돌진 구간에 맞춘다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Dash", meta=(ClampMin="1"))
	float DashSpeed = 5000.0f;

	// 제동 시간은 거리와 독립적으로 지정한다. 슬라이드 거리 ≈ 착지 속도 * 시간 * 0.3.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Dash", meta=(ClampMin="0"))
	float SlideDuration = 0.625f;

	// 돌진 시작부터 Ability가 끝날 때까지 플레이어 폰과 서로 막지 않는다(뚫고 지나감). 공격 판정은 그대로 맞는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Dash")
	bool bPassThroughPlayers = false;

	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual bool UsesPreparation() const override { return false; }
	virtual bool CanAttackFrom(const ABossBaseCharacter* Boss, const AActor* Target, const UBossPatternData* Pattern,
		const FVector& Start) const override;
	virtual bool CanTrackAttackTarget() const override;
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;

private:
	void StartDash();
	UFUNCTION()
	void StartSlide();
	void StopDashMovement(bool bStopVelocity = true);
	void SetPassThroughPlayers(bool bEnable);

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> DashMovementTask;

	UPROPERTY(Transient)
	TObjectPtr<UCurveFloat> SlideSpeedCurve;

	FVector DashDirection = FVector::ZeroVector;
	bool bSliding = false;
	TArray<TWeakObjectPtr<APawn>> PassThroughPawns;
};
