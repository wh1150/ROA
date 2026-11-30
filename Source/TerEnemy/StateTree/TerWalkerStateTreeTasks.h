#pragma once

#include "CoreMinimal.h"
#include "StateTreeTaskBase.h"
#include "TerWalkerStateTreeTasks.generated.h"

class ATerWalkerCharacter;
class ATerWalkerAIController;

USTRUCT()
struct FTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ATerWalkerAIController> AIController;

	UPROPERTY()
	TObjectPtr<ATerWalkerCharacter> Enemy;
};

USTRUCT(meta=(DisplayName="Walker Idle"))
struct TERENEMY_API FWalkerIdleTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FWalkerIdleTask();

	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Walker Dodge"))
struct TERENEMY_API FWalkerDodgeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FWalkerDodgeTask();

	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Walker Hit Reacting"))
struct TERENEMY_API FWalkerHitReactingTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FWalkerHitReactingTask();

	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};

USTRUCT(meta=(DisplayName="Walker Return Home"))
struct TERENEMY_API FWalkerReturnHomeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FWalkerReturnHomeTask();

	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Walker Turn To Init"))
struct TERENEMY_API FWalkerTurnToInitTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};
