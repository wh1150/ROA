#pragma once

#include "Boss/Stalker/TerStalkerSlamAbility.h"
#include "TerStalkerBellyDropAbility.generated.h"

// 스토커 주저앉기(추적형). 몽타주는 몸통만 움직이고 다리는 절차적으로 딛는다.
// Commit 전까지 몸을 돌리지 않고 타겟 쪽으로 걸어오다가(기본 이동 속도), 타겟이 StopRadius 안에 들어오면 멈춘다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerBellyDropAbility : public UStalkerSlamAbility
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BellyDrop")
	bool bFollowTarget = true;

	// 보스 중심에서 타겟까지 이 거리(수평) 안이면 더 걷지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|BellyDrop", meta=(ClampMin="0", Units="cm"))
	float StopRadius = 150.0f;

protected:
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;

private:
	void UpdateFollow();
	void StopFollow();

	FTimerHandle FollowTimer;
	bool bFollowing = false;
};
