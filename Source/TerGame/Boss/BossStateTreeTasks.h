#pragma once

#include "StateTreeTaskBase.h"
#include "GameplayAbilitySpec.h"
#include "BossStateTreeTasks.generated.h"

class ABossAIController;
class UAnimMontage;

USTRUCT()
struct FBossTurnToTargetTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ABossAIController> AIController;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveTurnMontage;

	float TurnStartYaw = 0.0f;
	float TurnYawDelta = 0.0f;
	float TurnDuration = 0.0f;
	float TurnElapsed = 0.0f;

	bool bRotationPolicySaved = false;
	bool bPreviousOrientRotationToMovement = false;
	bool bPreviousUseControllerDesiredRotation = false;
	bool bPreviousUseControllerRotationYaw = false;
};

// 공격 전에 정지해서 방향을 맞춘다. 공격 및 후딜 중 회전은 이 Task에서 처리하지 않는다.
USTRUCT(meta=(DisplayName="Boss Turn To Target"))
struct TERGAME_API FBossTurnToTargetTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBossTurnToTargetTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT()
struct FBossAttackTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ABossAIController> AIController;

	FGameplayAbilitySpecHandle AbilityHandle;
};

// AI 스키마의 Controller에 바인딩한다. 완료는 선택한 Spec 하나만 감시한다.
USTRUCT(meta=(DisplayName="Boss Attack"))
struct TERGAME_API FBossAttackTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FBossAttackTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
