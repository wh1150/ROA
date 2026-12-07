#pragma once

#include "Boss/Stalker/TerStalkerAttackAbility.h"
#include "TerStalkerLegStabAbility.generated.h"

// 스토커 다리 찍기. 몽타주 하나를 6개 다리가 돌려쓴다: 타겟 방향에 가장 가까운(닿는) 다리를 골라
// 절차적 걸음 노드에 공격 다리로 지정하고, Commit 전까지 타겟을 따라 목표를 옮긴 뒤 고정한다.
// 다리 궤적과 몸 기울임은 몽타주의 LegAttack* 커브로 노드가 만들고, 나머지 다리는 절차적으로 딛는다.
// AttackWindow.Begin 이벤트(꽂히는 순간)에 그 다리 발끝에서 한 번 판정한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerLegStabAbility : public UStalkerAttackAbility
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	// 다리별 추적 범위(바닥의 직사각형, 월드 cm). 엉덩이(thigh 소켓)에서 시작해 보스 중심 -> 그 다리 발 방향으로
	// TrackNear ~ TrackFar, 좌우로 TrackHalfWidth. 목표는 이 안에서만 타겟을 따라가고 밖이면 가장자리에 멈춘다.
	// 6개 다리가 같은 값을 쓴다. bShowDebug면 추적 중 사각형을 그린다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegStab", meta=(ClampMin="0", Units="cm"))
	float TrackNear = 250.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegStab", meta=(ClampMin="0", Units="cm"))
	float TrackFar = 600.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegStab", meta=(ClampMin="0", Units="cm"))
	float TrackHalfWidth = 250.0f;

	// Commit 전까지 몸을 돌리지 않고 타겟 쪽으로 걸어간다(옆/뒤걸음 포함, 기본 이동 속도).
	// 타겟이 고른 다리의 추적 사각형 안에 들어오면 멈추고 제자리에서 찍는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegStab")
	bool bFollowTarget = true;

	// Commit 전 목표가 타겟을 따라가는 최대 속도.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegStab", meta=(ClampMin="0", Units="cm/s"))
	float TargetTrackSpeed = 900.0f;

	// 꽂히는 순간 발끝(ball 소켓) 판정 반지름.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegStab", meta=(ClampMin="1", Units="cm"))
	float HitRadius = 140.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegStab")
	bool bHitCanBeGuarded = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegStab", meta=(Categories="Ter.Attack"))
	FGameplayTag HitAttackTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegStab|Debug")
	bool bShowDebug = false;

protected:
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;
	// 찍을 다리(걸음 컴포넌트 다리 번호). 기본: 타겟이 추적 사각형 안에 드는 다리 중 타겟 방향에 가장 가까운 다리.
	virtual int32 ChooseLeg(const FVector& Goal) const;
	// 추적 중 타겟이 사각형 밖이면 따라 걸을지.
	virtual bool ShouldFollowTarget() const { return bFollowTarget; }
	// 이번 판정의 피해/경직 배율(시트 값에 곱한다).
	virtual float GetHitScale() const { return 1.0f; }
	// false면 절차적 공격 다리(다리 고르기/목표 추적/발끝 구체 판정)를 쓰지 않는다. 애니에 키로 찍은 다리와
	// 몽타주 공격 판정 노티파이를 쓰는 GA(MissileStab)가 덮어쓴다.
	virtual bool UsesStabLeg() const { return true; }

	void StartTracking();
	void StopTracking();
	// 고른 다리의 소켓/축/바닥 높이를 기록한다.
	bool UseLeg(int32 Index);
	int32 FindLeg(FName FootBone) const;

	int32 LegIndex = INDEX_NONE;
	bool bHit = false;   // 이번 찍기 판정을 했나(AttackWindow.Begin)

private:
	void UpdateTarget();
	void ApplyHit();
	// 목표를 다리 추적 사각형(Hip 기준, Axis 방향) 안으로 맞춘다. bOutInside: 원래 목표가 안에 있었나.
	FVector ClampToTrackArea(const FVector& Hip, const FVector& Axis, const FVector& Goal, bool* bOutInside = nullptr) const;
	void DrawTrackArea(const FVector& Hip, const FVector& Axis, float Z) const;
	FVector GetHip() const;
	// 추적 사각형 방향(월드). 몸이 돌면 함께 돈다.
	FVector GetLegAxis() const;

	FVector LegAxis = FVector::ForwardVector;   // 보스 중심 -> 고른 다리 발(수평, 액터 기준), 다리를 고를 때 정한다
	float GroundZ = 0.0f;
	FName ThighSocket;
	FName BallSocket;
	FVector Target = FVector::ZeroVector;
	FTimerHandle TrackTimer;
	bool bTracking = false;
	double LastTrackTime = 0.0;
};
