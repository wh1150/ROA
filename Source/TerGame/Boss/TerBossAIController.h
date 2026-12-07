#pragma once

#include "AIController.h"
#include "Boss/TerBossPrepareMovement.h"
#include "TerBossAIController.generated.h"

class UStateTreeAIComponent;
class UAnimMontage;
class UBossPatternData;

UENUM(BlueprintType)
enum class EBossAction : uint8
{
	Inactive,
	Approach,
	Attack,
	Stagger,
	Dead,
	TurnToTarget,
	Reposition
};

// StateTree AI 스키마에서 이 Controller를 지정하고 Target/거리/상태를 바인딩한다.
UCLASS(Blueprintable)
class TERGAME_API ABossAIController : public AAIController
{
	GENERATED_BODY()

public:
	ABossAIController();
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnUnPossess() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UStateTreeAIComponent> StateTreeComponent;

	// UE 5.8 StateTree 바인딩 목록에 표시되도록 에디터 가시성을 함께 선언한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	TObjectPtr<AActor> TargetActor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	float DistanceToTarget = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	float AngleToTarget = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	EBossAction DesiredAction = EBossAction::Inactive;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Boss")
	TObjectPtr<UBossPatternData> PendingPattern;
	FBossMovementPlan PendingMovementPlan;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	FString DecisionReason;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Decision", meta=(ClampMin="0.05"))
	float DecisionInterval = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Decision", meta=(ClampMin="0.1"))
	float PreparationTimeout = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Decision", meta=(ClampMin="0"))
	float RearTargetHoldTime = 0.35f;

	// 아래 공통값은 BalanceRow가 있으면 StartCombat 때 DT로 덮어쓴다. BP 기본값은 보존한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0"))
	float ApproachDistance = 600.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0"))
	float AttackTurnSpeed = 180.0f;

	// 지금 거리에서 쓸 패턴이 없고 준비된 패턴이 모두 더 먼 거리용이면, 가장 가까운 최소 거리 + 이 값까지 물러난다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Decision", meta=(ClampMin="0", Units="cm"))
	float BackOffMargin = 150.0f;

	// 공격 시작 전 정렬 허용각. 몽타주 재생 중에는 다시 정렬 상태로 전환하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0", ClampMax="180"))
	float AttackFacingTolerance = 15.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0"))
	float RepositionDistance = 650.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0", ClampMax="180"))
	float RepositionAngle = 100.0f;

	// 회전 몽타주가 없을 때의 보정 속도(deg/s). 몽타주 회전은 재생 시간 동안 현재 타겟 방향까지 돈다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="1"))
	float TurnToTargetSpeed = 180.0f;

	// 회전 전용 Slot을 사용하는 몽타주. 실제 회전은 StateTree Task에서 처리한다.
	// 타겟과의 각도가 90도 미만이면 90도 몽타주, 이상이면 180도 몽타주를 쓴다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Turn")
	TObjectPtr<UAnimMontage> Turn90LeftMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Turn")
	TObjectPtr<UAnimMontage> Turn90RightMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Turn")
	TObjectPtr<UAnimMontage> Turn180LeftMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Turn")
	TObjectPtr<UAnimMontage> Turn180RightMontage;

	// Observe 동안 반복 재생하는 옆걸음 몽타주 후보(좌/우 등). 진입할 때마다 하나를 무작위로 고른다.
	// 루트모션으로 이동하고 회전은 StateTree Task에서 처리한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Observe")
	TArray<TObjectPtr<UAnimMontage>> ObserveMontages;

	// Observe 중 타겟을 바라보는 회전 속도(deg/s). 옆걸음이 타겟 주위를 도는 원이 된다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Observe", meta=(ClampMin="1"))
	float ObserveTurnSpeed = 360.0f;

	// 전투 중 타겟을 Gameplay 포커스로 잡는다. 포탑/조준 AnimBP가 포커스를 읽고,
	// 보스 CMC의 bUseControllerDesiredRotation이 켜져 있으면 몸도 RotationRate로 타겟을 향한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	bool bFocusTargetDuringCombat = false;

	// 서 있을 때 타겟이 정면에서 이 각도(deg) 밖으로 벗어나야 몸을 돌리기 시작한다. 0이면 항상 바라본다.
	// 포커스 회전과 Observe 회전에 적용하고, 이동 중이나 공격 정렬 회전에는 적용하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Turn", meta=(ClampMin="0", ClampMax="180"))
	float IdleTurnStartAngle = 0.0f;

	// 돌기 시작한 뒤 이 각도 안으로 들어오면 멈춘다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Turn", meta=(ClampMin="0", ClampMax="180"))
	float IdleTurnStopAngle = 5.0f;

	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;
	// 서 있는 보스가 지금 몸을 타겟 쪽으로 돌려야 하는지. 시작/정지 각도 사이에서는 이전 상태를 유지한다.
	bool ShouldTurnBodyToTarget();

	void TurnTowardsTarget(float DeltaSeconds);

	// 새 패턴은 완료/실패 후에 고른다. 준비 중에는 같은 예약을 유지한다.
	UFUNCTION(BlueprintCallable, Category="Boss")
	void DecideNextAction(bool bForce = false);

	void ClearPendingPattern(float RetryDelay = 0.0f);
	// 예약 하나당 회전 몽타주는 한 번만 쓴다. 나머지 방향 오차는 선딜 추적/준비 이동 중 회전이 맡는다.
	void MarkPendingTurnDone() { bPendingTurnDone = true; }
	float GetPendingFacingTolerance() const;
	virtual float GetSpacingDistance(float Margin) const;
	// false면 이번 결정에서 공격 패턴을 고르지 않고 간격 이동(GetSpacingDistance)만 한다. 후방 재배치 패턴은 막지 않는다.
	virtual bool CanSelectPattern() const { return true; }
	// false면 이 패턴을 지금 후보에서 뺀다(선택과 "이 거리에서 쓸 패턴이 있나" 검사 모두). 보스별 국면 규칙용.
	virtual bool IsPatternAllowed(const UBossPatternData* Pattern) const { return true; }
	// 0보다 크면 너무 가깝다: 이 거리까지 물러나야 준비된 패턴을 쓸 수 있다.
	float GetBackOffDistance() const;

	UFUNCTION(BlueprintCallable, Category="Boss")
	void StartCombat(AActor* InTarget);

	UFUNCTION(BlueprintCallable, Category="Boss")
	void EndCombat();

	UFUNCTION(BlueprintPure, Category="Boss")
	EBossAction GetDesiredAction() const;

private:
	void UpdateCombatContext();
	bool bCombatActive = false;
	bool bPendingTurnDone = false;
	bool bIdleTurning = false;
	double NextDecisionAt = 0.0;
	double RetryDecisionAt = 0.0;
	double PendingSince = 0.0;
	double RearTargetSince = -1.0;
};
