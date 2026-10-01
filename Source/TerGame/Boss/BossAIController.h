#pragma once

#include "AIController.h"
#include "BossAIController.generated.h"

class UStateTreeAIComponent;

UENUM(BlueprintType)
enum class EBossAction : uint8
{
	Inactive,
	Approach,
	Attack,
	Stagger,
	Dead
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

	UPROPERTY(BlueprintReadOnly, Category="Boss")
	TObjectPtr<AActor> TargetActor;

	UPROPERTY(BlueprintReadOnly, Category="Boss")
	float DistanceToTarget = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Boss")
	float AngleToTarget = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Boss")
	EBossAction DesiredAction = EBossAction::Inactive;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0"))
	float ApproachDistance = 600.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0"))
	float AttackTurnSpeed = 180.0f;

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
