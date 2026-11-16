#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Boss/TerBossPrepareMovement.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "TerBossAttackAbility.generated.h"

class UAnimMontage;
class UBossPatternData;
class ABossBaseCharacter;
class UAbilityTask_ApplyRootMotionConstantForce;
class UAbilityTask_ApplyRootMotionJumpForce;

UENUM(BlueprintType)
enum class EBossAttackPhase : uint8 { Inactive, Preparation, Windup, Active, Recovery, FollowThrough };

UENUM(BlueprintType)
enum class EBossAttackFacingPolicy : uint8 { PreAlign, WindupWindows };

// Montage 공격의 공통 실행 기반. 준비 이동/특수 판정은 파생 Ability에서 확장한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UBossAttackAbility : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UBossAttackAbility();
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UAnimMontage> AttackMontage;

	// 준비부터 후딜까지 받는 강인도 피해 배율. 1은 감소 없음, 0은 강인도 피해 차단.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Combat", meta=(ClampMin="0.0", ClampMax="1.0"))
	float PatternHyperArmorMultiplier = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	bool bTrackDuringWindup = true;

	// 회전 공격처럼 판정을 켠 채 따라가는 패턴용. 판정 구간에도 방향을 잠그지 않고 Tracking 구간대로 추적하며,
	// Tracking.End는 추적만 멈추고 방향을 확정하지 않는다(다음 Tracking.Begin에서 회전 한도를 새로 센다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Tracking")
	bool bTrackDuringAttackTrace = false;

	// 본 공격은 각 타의 Tracking Notify 구간에서 조준한다. 준비 이동의 사전 정렬은 별개다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Tracking")
	EBossAttackFacingPolicy FacingPolicy = EBossAttackFacingPolicy::WindupWindows;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	EBossAttackPhase AttackPhase = EBossAttackPhase::Inactive;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|Combat")
	bool bGuardableWindowOpen = false;

	// 배열 순서대로 범위가 맞는 준비 동작 하나를 선택한다. 도약 중에는 다시 선택하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Preparation")
	TArray<FBossPrepareOption> PrepareOptions;

	// Purpose=Reposition일 때 AttackMontage를 독립 도약으로 재생한다. 거리 0은 기존 몽타주만 재생.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Reposition")
	EBossPrepareMove RepositionMove = EBossPrepareMove::FrontHop;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Reposition", meta=(ClampMin="0"))
	float RepositionMoveDistance = 0.0f;

	// 준비 도약(PrepareOptions) 동안 타겟을 향해 도는 속도(deg/s). 정렬 없이 출발하고 도약 중에 방향을 맞춘다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Preparation", meta=(ClampMin="0"))
	float PrepareTurnSpeed = 540.0f;

	// 준비 이동이 필요한 공격만 지정한다. 가까운 타겟에게 준비 동작 후 본 공격을 재검사한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Preparation")
	TObjectPtr<UAnimMontage> PreparationMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Preparation", meta=(ClampMin="0"))
	float PreparationMaxTargetDistance = 300.0f;

	// 0이면 수치 이동을 사용하지 않는다. cm/s이며 Notify Movement 구간 동안만 적용한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Movement", meta=(ClampMin="0"))
	float MovementSpeed = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Movement")
	FVector MovementDirection = FVector::ForwardVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Preparation", meta=(ClampMin="0"))
	float PreparationMovementSpeed = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Preparation")
	FVector PreparationMovementDirection = -FVector::ForwardVector;

	// -1은 보스 공통 회전 속도. MaxAngle은 한 추적 구간에서 누적 회전할 수 있는 각도다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Tracking", meta=(ClampMin="-1"))
	float TrackingTurnSpeed = -1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Tracking", meta=(ClampMin="0", ClampMax="180"))
	float TrackingMaxAngle = 60.0f;

	bool CanPrepareAtDistance(float Distance) const;
	bool CanWindupApproachAtDistance(const UBossPatternData* Pattern, float Distance) const;
	virtual void UpdateWindupApproach(float DeltaSeconds);
	// ChaseWarpTargetName이 있으면 타겟 앞(ChaseWarpStrikeDistance) 지점을 Motion Warping 목표로 갱신한다.
	void UpdateChaseWarp(float DeltaSeconds);
	virtual void UpdateMovementSafety(float DeltaSeconds);
	bool BuildMovementPlan(const ABossBaseCharacter* Boss, const AActor* Target, const UBossPatternData* Pattern,
		FBossMovementPlan& OutPlan, FString& FailureReason) const;
	UFUNCTION(BlueprintPure, Category="Boss|Movement")
	bool CanExecuteInSpace(const ABossBaseCharacter* Boss, const AActor* Target, const UBossPatternData* Pattern,
		FString& FailureReason) const;

	// 0은 기존 동작. 첫 선딜의 Root Motion만 거리/속도/총 이동량에 맞춰 조절한다(확대는 WindupApproachMaxRootScale까지).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Windup", meta=(ClampMin="0"))
	float WindupApproachSpeed = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Windup", meta=(ClampMin="0"))
	float WindupApproachStopDistance = 250.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Windup", meta=(ClampMin="0"))
	float WindupApproachMaxDistance = 300.0f;

	// 접근 중 Root Motion을 키울 수 있는 최대 배율. 1은 기존 동작(줄이기만 함).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Windup", meta=(ClampMin="1", ClampMax="4"))
	float WindupApproachMaxRootScale = 1.0f;

	// 추적 구간(Tracking.Begin 순서)마다의 조준 보정: 타겟이 보스 정면선에서 비켜 있을 거리(cm, +는 오른쪽).
	// 오른팔 타격이면 주먹이 정면 오른쪽에 떨어지므로 +값을 준다. 몸이 서서히 그만큼 틀어진다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Attack")
	TArray<float> TrackingAimOffsets;

	// 달려드는 구간의 Motion Warping 목표 이름(몽타주의 Boss Chase Warp와 같아야 함). None이면 사용하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Chase")
	FName ChaseWarpTargetName = NAME_None;

	// 구간 끝(디딤발) 기준 타격이 닿는 거리. 목표 = 타겟 위치 - 방향 * 이 값.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Chase", meta=(ClampMin="0", Units="cm"))
	float ChaseWarpStrikeDistance = 265.0f;

	// 타격 사이의 추적 구간(Tracking.Begin)마다 접근을 다시 연다. 이동 거리 한도도 구간마다 새로 센다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Windup")
	bool bWindupApproachEveryWindow = false;
	bool RequiresAttackPreAlignment() const { return FacingPolicy == EBossAttackFacingPolicy::PreAlign; }

	// Montage Notify가 보내는 Boss.Event 또는 Ter.Combat.Event 하위 이벤트.
	UFUNCTION(BlueprintImplementableEvent, Category="Boss")
	void OnAttackEvent(const FGameplayEventData& EventData);

	// 같은 접촉으로 피해/방어를 처리한다. bCanBeGuarded는 해당 공격 프로필의 허용값이다.
	UFUNCTION(BlueprintImplementableEvent, Category="Boss|Combat")
	void OnAttackTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded, FGameplayTag ReactionStageOverride);

	// 취소로 Window End Notify가 생략되어도 파생 BP에서 판정/추가 상태를 정리한다.
	UFUNCTION(BlueprintImplementableEvent, Category="Boss")
	void OnAttackFinished(bool bWasCancelled);

protected:
	virtual bool UsesPreparation() const { return true; }
	virtual bool CanAttackFrom(const ABossBaseCharacter* Boss, const AActor* Target, const UBossPatternData* Pattern,
		const FVector& Start) const;
	void FailSpatialMovement(const TCHAR* Reason);
	// 방향 확정은 공통 처리하고, 특수 이동은 확정 후 추적 재개를 차단한다.
	void LockAttackDirection();
	virtual bool CanTrackAttackTarget() const;
	// 한 몽타주 안에서 공격을 다시 시작하는 파생 Ability용: 선딜 접근 이동량을 지금 위치에서 새로 센다.
	void ResetWindupApproach();

	// C++ 파생 Ability용 이벤트 연결점. BP의 OnAttackEvent보다 먼저 호출된다.
	virtual void HandleBossEvent(const FGameplayEventData& EventData) {}

	// 파생 Ability가 판정 접촉을 걸러낼 때 쓴다. false면 이 접촉은 피해/BP 이벤트 없이 무시된다.
	virtual bool ShouldProcessAttackTraceHit(const FHitResult& Hit, FName HitId) { return true; }

	// 본 공격으로 재생할 Montage. TargetAngle은 보스 정면 기준 타겟 각도(+는 오른쪽).
	virtual UAnimMontage* SelectAttackMontage(float TargetAngle) const;

private:
	TWeakObjectPtr<UTerPoiseComponent> PatternHyperArmorComponent;
	FTerHyperArmorHandle PatternHyperArmorHandle;

	UFUNCTION()
	void HandleAttackTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded, FGameplayTag ReactionStageOverride);

	UFUNCTION()
	void HandleAttackTraceWindow(bool bActive);

	const FBossPrepareOption* FindPrepareOption(float Distance) const;
	void StartPrepareLeap();
	void StopPrepareLeap();
	UFUNCTION()
	void OnPrepareLeapFinished();
	void FinishPrepareLanding();
	void OnPrepareLeapTimeout();

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_ApplyRootMotionJumpForce> PrepareJumpTask;
	FBossLeapParams PrepareLeapParams;
	FVector PrepareDirection = FVector::ZeroVector;
	FTimerHandle PrepareLeapTimeout;
	FBossMovementPlan MovementPlan;
	FVector LastMovementLocation = FVector::ZeroVector;
	float BlockedMovementTime = 0.0f;
	int32 BlockedMovementFrames = 0;
	bool bGroundRootMotionBlocked = false;
	float PreviousGroundRootScale = 1.0f;
	bool bLeapMontage = false;
	bool bLeapStarted = false;
	// 타겟 기준 준비 도약은 이륙 순간의 타겟 위치로 방향/거리를 다시 계산한다.
	bool bPrepareToTarget = false;
	EBossPrepareMove PrepareMove = EBossPrepareMove::FrontHop;
	float PrepareTargetDistance = 0.0f;

	void PlayPatternMontage(UAnimMontage* Montage, bool bPreparation);
	void StartAttackMontage();
	void StartPatternMovement();
	void StopPatternMovement();

	UFUNCTION()
	void OnPreparationCompleted();

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> MovementTask;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> PlayingMontage;
	bool bPlayingPreparation = false;
	UFUNCTION()
	void OnMontageCompleted();

	UFUNCTION()
	void OnMontageCancelled();

	UFUNCTION()
	void OnGameplayEvent(FGameplayEventData EventData);

	bool bPreviousOrientRotationToMovement = false;
	bool bPreviousUseControllerDesiredRotation = false;
	bool bPreviousUseControllerRotationYaw = false;
	bool bMovementPolicySaved = false;
	bool bEndingAttack = false;
	bool bDirectionCommitted = false;
	bool bWindupApproachFinished = false;
	bool bWindupRootScaleSaved = false;
	float PreviousWindupRootScale = 1.0f;
	float WindupApproachTravelled = 0.0f;
	FVector LastWindupApproachLocation = FVector::ZeroVector;
	FVector LastChaseLocation = FVector::ZeroVector;
	int32 TrackingWindowIndex = 0;
	float ChaseStrideScale = 1.0f;
	float ChaseStrideMeasured = 1.0f;
	bool bChaseStrideInWindow = false;
	void StopWindupApproach();
};
