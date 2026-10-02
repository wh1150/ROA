#pragma once

#include "AIController.h"
#include "BossAIController.generated.h"

class UStateTreeAIComponent;
class UAnimMontage;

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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0"))
	float ApproachDistance = 600.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0"))
	float AttackTurnSpeed = 180.0f;

	// 공격 시작 전 정렬 허용각. 몽타주 재생 중에는 다시 정렬 상태로 전환하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0", ClampMax="180"))
	float AttackFacingTolerance = 15.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0"))
	float RepositionDistance = 650.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0", ClampMax="180"))
	float RepositionAngle = 100.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="1"))
	float TurnToTargetSpeed = 180.0f;

	// 회전 전용 Slot을 사용하는 몽타주. 실제 회전은 StateTree Task에서 처리한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Turn")
	TObjectPtr<UAnimMontage> Turn90LeftMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Turn")
	TObjectPtr<UAnimMontage> Turn90RightMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Turn")
	TObjectPtr<UAnimMontage> Turn180LeftMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Turn")
	TObjectPtr<UAnimMontage> Turn180RightMontage;

	void TurnTowardsTarget(float DeltaSeconds);

	UFUNCTION(BlueprintCallable, Category="Boss")
	void StartCombat(AActor* InTarget);

	UFUNCTION(BlueprintCallable, Category="Boss")
	void EndCombat();

	UFUNCTION(BlueprintPure, Category="Boss")
	EBossAction GetDesiredAction() const;

private:
	void UpdateCombatContext();
	bool bCombatActive = false;
};
