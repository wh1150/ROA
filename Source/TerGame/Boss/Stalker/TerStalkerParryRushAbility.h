#pragma once

#include "Boss/Stalker/TerStalkerAttackAbility.h"
#include "TerStalkerParryRushAbility.generated.h"

// 스토커 "저스트회피로만 패링되는" 연쇄 찌르기 (user, 2026-11-23).
// 몽타주 흐름: 예고 -> 개시타(가드 불가, 저스트회피로 피하는 한 방) -> 연쇄 찌르기 + 마무리(전부 패링 가능, 평속에선
// 너무 빨라 패링이 안 된다) -> Recover 또는 Broken.
//   SlowCheckEvent  개시타 판정 직후. 타겟이 저스트회피 상태(State_JustDodge)면 이 패턴이 슬로우를 직접 잡는다:
//                   월드 SlowMultiplier배, 타겟만 정상 속도. 플레이어 쪽 회피 슬로우(불릿타임)가 끝나도 이어진다.
//   ParryHitIdPrefix로 시작하는 판정이 닿을 때 타겟이 패링 중(State_PerfectGuard)이면 패링 수를 센다.
//                   패링이 아니면(맞음, 일반 가드, 회피) 슬로우를 바로 푼다.
//   SlowEndEvent    연타가 끝난 뒤 슬로우를 푼다. 몽타주가 끊겨 Ability가 끝나도 푼다.
//   BranchEvent     슬로우가 끝까지 살아 있고(닿은 연타를 하나도 놓치지 않음) 패링 수가 RequiredParries 이상이면
//                   다음 섹션을 BrokenSection(대형 빈틈)으로, 아니면 기본 연결(Recover). 위치에 따라 닿지 않는 찌르기가
//                   있어도 닿은 것을 다 막았으면 성공이다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerParryRushAbility : public UStalkerAttackAbility
{
	GENERATED_BODY()

public:
	// 공격 중 이동(UStalkerAttackAbility)을 쓰지 않는다. ParryRush: 연타 중 추적을 자체로 한다.
	virtual bool AllowsAttackMove() const override { return false; }
	UStalkerParryRushAbility();
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush")
	FGameplayTag SlowCheckEvent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush")
	FGameplayTag SlowEndEvent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush")
	FGameplayTag BranchEvent;

	// 연타/마무리 판정의 HitId 접두어. 이 판정들만 패링 수를 세고 슬로우 유지 조건이 된다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush")
	FString ParryHitIdPrefix = TEXT("ParryRush");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush", meta=(ClampMin="0"))
	int32 RequiredParries = 1;

	// 이 패턴이 거는 슬로우의 월드 배율. 저스트회피 슬로우와 같은 0.2가 기본.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush", meta=(ClampMin="0.01", ClampMax="1"))
	float SlowMultiplier = 0.2f;

	// 안전장치: SlowEndEvent가 오지 않아도 이 실시간(초) 뒤엔 풀린다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush", meta=(ClampMin="0.1", Units="s"))
	float MaxSlowDuration = 8.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush")
	FName AttackSection = TEXT("Attack");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush")
	FName BrokenSection = TEXT("Broken");

	// 연타 구간 추적 (user, 2026-11-23: 루트 모션 전진 대신 플레이어를 따라붙게). ChaseBeginEvent ~ ChaseEndEvent 동안
	// 매 틱 타겟 쪽으로 ChaseTurnSpeed로 돌고, ChaseStopDistance보다 멀면 ChaseSpeed로 다가간다(다리는 절차적 보행).
	// 개시타가 플레이어를 밀어내도(보스 메시가 Pawn을 막는다) 휩쓸기 범위 안으로 다시 들어간다. 월드 시간 기준이라
	// 슬로우 중에는 같이 느려진다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush|Chase")
	FGameplayTag ChaseBeginEvent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush|Chase")
	FGameplayTag ChaseEndEvent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush|Chase", meta=(ClampMin="0", Units="cm/s"))
	float ChaseSpeed = 300.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush|Chase", meta=(ClampMin="0", Units="deg/s"))
	float ChaseTurnSpeed = 120.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|ParryRush|Chase", meta=(ClampMin="0", Units="cm"))
	float ChaseStopDistance = 450.0f;

protected:
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;
	virtual bool ShouldProcessAttackTraceHit(const FHitResult& Hit, FName HitId) override;

private:
	AActor* GetTarget() const;
	void StartSlow(AActor* Target);
	void StopSlow();
	void TickChase();
	void StopChase();

	FGuid SlowHandle;
	bool bChasing = false;
	FTimerHandle ChaseTimer;
	// 패턴 동안 메시가 Pawn을 막지 않게 한다(휩쓸기가 플레이어를 밀어내 범위 밖으로 보냈다). 캡슐은 그대로 막는다.
	bool bMeshPawnSaved = false;
	TEnumAsByte<ECollisionResponse> SavedMeshPawnResponse = ECR_Block;
	int32 ParryCount = 0;
};
