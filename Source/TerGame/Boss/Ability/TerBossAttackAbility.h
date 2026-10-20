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
	void UpdateWindupApproach(float DeltaSeconds);
	virtual void UpdateMovementSafety(float DeltaSeconds);
	bool BuildMovementPlan(const ABossBaseCharacter* Boss, const AActor* Target, const UBossPatternData* Pattern,
		FBossMovementPlan& OutPlan, FString& FailureReason) const;
	UFUNCTION(BlueprintPure, Category="Boss|Movement")
	bool CanExecuteInSpace(const ABossBaseCharacter* Boss, const AActor* Target, const UBossPatternData* Pattern,
		FString& FailureReason) const;

	// 0은 기존 동작. 첫 선딜의 Root Motion만 거리/속도/총 이동량에 맞춰 줄인다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Windup", meta=(ClampMin="0"))
	float WindupApproachSpeed = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Windup", meta=(ClampMin="0"))
	float WindupApproachStopDistance = 250.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Windup", meta=(ClampMin="0"))
	float WindupApproachMaxDistance = 300.0f;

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

	// C++ 파생 Ability용 이벤트 연결점. BP의 OnAttackEvent보다 먼저 호출된다.
	virtual void HandleBossEvent(const FGameplayEventData& EventData) {}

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
	void StopWindupApproach();
};
