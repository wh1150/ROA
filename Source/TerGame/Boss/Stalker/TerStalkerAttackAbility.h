#pragma once

#include "Boss/Ability/TerBossAttackAbility.h"
#include "TerStalkerAttackAbility.generated.h"

class UAbilityTask_ApplyRootMotionConstantForce;

// 거리 조절 이동 방식. 스토커는 점프 대신 땅에 붙어 움직인다.
UENUM(BlueprintType)
enum class EStalkerRepositionMove : uint8
{
	// 걸음: 타겟을 바라본 채 뒤/앞/옆으로 걷는다. 목표 거리에 닿으면 바로 멈춘다.
	Walk,
	// 낮고 빠른 이동: 정해진 시간 동안 일정 속도로 미끄러지듯 이동한다.
	Dash
};

USTRUCT(BlueprintType)
struct TERGAME_API FStalkerRepositionOption
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EStalkerRepositionMove Move = EStalkerRepositionMove::Walk;

	// 타겟이 이 거리 안에 있을 때 쓴다(배열 순서대로 처음 맞는 하나).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", Units="cm"))
	float MinTargetDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", Units="cm"))
	float MaxTargetDistance = 500.0f;

	// 이 거리가 될 때까지 움직인다. 지금보다 멀면 물러나고 가까우면 다가간다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", Units="cm"))
	float TargetDistance = 800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1", Units="cm/s"))
	float Speed = 350.0f;

	// 0이면 곧장 뒤/앞, 1이면 완전히 옆으로. 옆 방향은 바닥이 비어 있는 쪽을 고른다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1"))
	float StrafeRatio = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1", Units="s"))
	float MaxDuration = 1.5f;

	// 이동 중 몸통 동작. 루트 모션이 없으면 GA가 Speed로 밀고 다리는 절차적 보행이 디딘다.
	// 루트 모션이 있으면 애니메이션이 직접 옮기며(Speed/StrafeRatio/MaxDuration 무시), 몽타주가 끝날 때 공격으로 넘어간다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UAnimMontage> Montage;
};

// 스토커 공격 Ability 공통 기반 (user, 2026-11-17: 공용 GA는 건드리지 않고 스토커 전용으로).
// 패턴이 골라졌는데 타겟 거리가 RepositionOptions의 범위에 들면, 본 공격 전에 먼저 걷거나 낮게 빠르게 이동해
// 거리를 맞춘 뒤 원래 공격 흐름(UBossAttackAbility)을 시작한다. 옵션이 비어 있으면 동작은 이전과 같다.
// 가까운 거리에서도 골라지게 하려면 DA의 하드 범위도 그 거리까지 넓혀야 한다(셀렉터는 공용 범위 검사만 한다).
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerAttackAbility : public UBossAttackAbility
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Reposition")
	TArray<FStalkerRepositionOption> RepositionOptions;

	// 이동하는 동안 타겟을 향해 도는 속도(deg/s).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Reposition", meta=(ClampMin="0"))
	float RepositionTurnSpeed = 240.0f;

	// 목표 거리와 이만큼 차이 나면 이미 맞은 것으로 본다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Reposition", meta=(ClampMin="0", Units="cm"))
	float RepositionTolerance = 60.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Reposition", meta=(ClampMin="0", Units="s"))
	float RepositionMontageBlendOut = 0.2f;

	// 루트 모션 몽타주로 이동할 때 필요한 거리에 맞춰 늘이거나 줄이는 배율 한계(최소, 최대).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Reposition")
	FVector2D RepositionRootMotionScaleRange = FVector2D(0.7f, 1.3f);

	bool IsRepositioning() const { return bRepositioning; }

	// 공격 중 이동 (user 2026-11-26, 존 설계 4단계): 레드 패턴(시트 적정 거리 최대가 레드 존 안 = 붙어야 하는 집게
	// 패턴)만, 공격하는 동안에도 몸통이 타겟을 보고 타겟이 목표 존 거리(스토커 컨트롤러의 존 감독) 밖이면
	// 공격에 안 쓰는 다리(절차적 보행)로 따라붙거나 물러난다. 존 안이면 돌기만 한다. 추적 구간(선딜)은 기존 추적과
	// GA별 맞춤 걸음이 맡으므로 쉬고, 후딜도 기본은 멈춘다. 몽타주 루트 모션 위에 더하기(Additive) 힘으로 얹는다.
	// 자체 이동이 있는 GA는 AllowsAttackMove()를 false로 덮어쓴다(MissileStab 접근 구간 등).
	virtual bool AllowsAttackMove() const { return bAllowAttackMove; }

	// 추적 구간 동안 GA가 직접 걷는지(LegSweep 맞춤 걷기). 그렇다면 거리 유지 이동은 추적 구간에 쉰다.
	virtual bool WalksDuringTracking() const { return false; }

	// 같은 C++ 클래스를 쓰는 GA 중 일부만 끌 때. 레드 패턴이어도 끄면 쓰지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove")
	bool bAllowAttackMove = true;

	// 0이면 보스의 걷기 최대 속도(MaxWalkSpeed)를 쓴다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove", meta=(ClampMin="0", Units="cm/s"))
	float AttackMoveSpeed = 0.0f;

	// 0에서 최대 속도까지 걸리는 시간. 무거운 몸이 버티다 따라붙는 느낌.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove", meta=(ClampMin="0.01", Units="s"))
	float AttackMoveAccelTime = 0.3f;

	// 추적 구간 밖(판정 직전~마무리)에서 타겟을 향해 도는 속도.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove", meta=(ClampMin="0", Units="deg/s"))
	float AttackMoveTurnSpeed = 90.0f;

	// 판정이 켜진 동안(AttackWindow)의 회전 속도. 낮게 둬야 옆으로 피하는 회피가 통한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove", meta=(ClampMin="0", Units="deg/s"))
	float AttackMoveActiveTurnSpeed = 30.0f;

	// 후딜(Recovery)에도 움직일지. 끄면 후딜에는 멈춰서 딜타임을 준다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove")
	bool bMoveDuringRecovery = false;

	// 타겟이 존 경계 밖으로 나가면 따라가기 시작하고, 경계에서 이만큼 안쪽으로 들어와야 멈춘다.
	// 멈췄다 달렸다 하는 플레이어 때문에 보스가 경계에서 섰다 갔다 떨지 않게 하는 여유.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove", meta=(ClampMin="0", Units="cm"))
	float AttackMoveStopDepth = 120.0f;

	// 거리 유지 모드(존과 무관, 그린 패턴도 사용). 타겟을 이 거리(보스 중심~타겟, cm)에 두도록 앞뒤로만 움직인다.
	// 오차에 비례해 속도를 내므로(AttackMoveSpeed가 상한) 멀리 벌어지면 따라붙고, 가까워질수록 느려져 파고들지 않는다.
	// 회전은 추적 구간(Tracking)이 맡고, 추적 중에도 움직인다. Anchored 구간·후딜에는 멈춘다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove")
	bool bAttackMoveKeepDistance = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove", meta=(ClampMin="0", Units="cm", EditCondition="bAttackMoveKeepDistance"))
	float AttackMoveKeepDistance = 800.0f;

	// 이 오차 안이면 움직이지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove", meta=(ClampMin="0", Units="cm", EditCondition="bAttackMoveKeepDistance"))
	float AttackMoveKeepTolerance = 80.0f;

	// 오차를 메우는 데 걸리게 할 시간. 작을수록 빨리 붙는다(속도 = 오차 / 이 시간, 상한 AttackMoveSpeed).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove", meta=(ClampMin="0.05", Units="s", EditCondition="bAttackMoveKeepDistance"))
	float AttackMoveKeepResponse = 0.6f;

	// 너무 가까울 때 물러나는 속도 비율(0이면 물러나지 않는다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|AttackMove", meta=(ClampMin="0", ClampMax="1", EditCondition="bAttackMoveKeepDistance"))
	float AttackMoveKeepBackScale = 0.5f;

protected:
	// 지금 재생 중인 몽타주에서 현재 추적 구간(끝 이벤트가 Commit인 Boss Gameplay Window)이 끝날 때까지 남은 시간. 없으면 -1.
	// 선딜 맞춤 걷기(LegSweep, MissileStab)가 남은 거리를 이 시간에 나눠 걷는다.
	float GetTimeToCommit(const class ABossBaseCharacter* Boss) const;

private:
	bool IsRedZonePattern() const;
	void StartAttackMove();
	void StopAttackMove();
	// 다음 틱마다 다시 예약된다(리포지션 이동과 같은 방식).
	void TickAttackMove(int32 Serial);

	bool bAttackMoving = false;
	// 따라가는 중(+1: 다가감, -1: 물러남, 0: 멈춤). 경계에서 떨지 않게 상태로 둔다.
	int32 AttackMoveDir = 0;
	int32 AttackMoveSerial = 0;
	uint16 AttackMoveRootMotionID = 0;
	FVector AttackMoveVelocity = FVector::ZeroVector;

	bool TryStartReposition(const FGameplayAbilityActorInfo* ActorInfo);
	// 다음 틱마다 다시 예약된다. 파생 GA들이 UpdateWindupApproach를 각자 덮어쓰므로 그 경로에 끼지 않는다.
	void TickReposition(int32 Serial);
	void StopRepositionMovement();
	void FinishReposition();

	bool bRepositioning = false;
	bool bResumingAttack = false;
	int32 RepositionSerial = 0;
	float RepositionElapsed = 0.0f;
	float RepositionDuration = 0.0f;
	float RepositionGoal = 0.0f;
	// 목표 거리 쪽으로 움직이는 성분이 있을 때만 거리 도달로 끝낸다(완전 옆걸음은 시간으로 끝난다).
	bool bRepositionRadial = true;
	bool bRootMotionReposition = false;
	float SavedRootMotionScale = 1.0f;
	bool bMovingAway = true;
	bool bSavedOrientToMovement = false;
	bool bSavedControllerDesiredRotation = false;
	bool bSavedControllerYaw = false;

	FGameplayAbilitySpecHandle SavedHandle;
	const FGameplayAbilityActorInfo* SavedActorInfo = nullptr;
	FGameplayAbilityActivationInfo SavedActivationInfo;
	FGameplayEventData SavedTrigger;
	bool bHasSavedTrigger = false;

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> RepositionTask;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> RepositionMontage;
};
