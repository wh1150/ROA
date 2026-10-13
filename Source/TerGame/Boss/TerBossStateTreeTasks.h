#pragma once

#include "StateTreeTaskBase.h"
#include "GameplayAbilitySpec.h"
#include "TerBossStateTreeTasks.generated.h"

class ABossAIController;
class UAnimMontage;

USTRUCT()
struct FBossDecideTaskInstanceData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ABossAIController> AIController;
};

USTRUCT(meta=(DisplayName="Boss Decide"))
struct TERGAME_API FBossDecideTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBossDecideTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};

USTRUCT()
struct FBossSpacingTaskInstanceData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ABossAIController> AIController;

	UPROPERTY(EditAnywhere, Category="Parameter", meta=(ClampMin="0"))
	float StopMargin = 40.0f;
	UPROPERTY(EditAnywhere, Category="Parameter", meta=(ClampMin="0.1"))
	float RepathInterval = 0.25f;
	UPROPERTY(EditAnywhere, Category="Parameter", meta=(ClampMin="0.1"))
	float Timeout = 5.0f;

	FVector LastGoal = FVector::ZeroVector;
	float Elapsed = 0.0f;
	float RepathElapsed = 0.0f;
	bool bMoveRequested = false;
};

// 중심 간 공격 거리와 같은 기준으로 접근한다. 일반 MoveTo의 반경 합산을 사용하지 않는다.
USTRUCT(meta=(DisplayName="Boss Combat Spacing"))
struct TERGAME_API FBossSpacingTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBossSpacingTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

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
struct FBossObserveTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ABossAIController> AIController;

	// 이 시간 전에는 행동이 정해져도 대기를 끝내지 않는다. 기존 Observe Delay와 같은 값이다.
	UPROPERTY(EditAnywhere, Category="Parameter", meta=(ClampMin="0"))
	float MinDuration = 0.5f;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveObserveMontage;

	float Elapsed = 0.0f;

	bool bRotationPolicySaved = false;
	bool bPreviousOrientRotationToMovement = false;
	bool bPreviousUseControllerDesiredRotation = false;
	bool bPreviousUseControllerRotationYaw = false;
};

// 타겟을 바라본 채 Observe 몽타주(옆걸음 루트모션)를 반복 재생한다. 바라보며 옆으로 걸어 타겟 주위를 돈다.
USTRUCT(meta=(DisplayName="Boss Observe"))
struct TERGAME_API FBossObserveTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBossObserveTaskInstanceData;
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
