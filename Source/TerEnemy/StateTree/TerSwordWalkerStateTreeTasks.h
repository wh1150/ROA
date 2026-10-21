#pragma once

#include "CoreMinimal.h"
#include "StateTreeTaskBase.h"
#include "TerSwordWalkerStateTreeTasks.generated.h"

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

USTRUCT(meta=(DisplayName="Sword Walker Idle"))
struct TERENEMY_API FSwordWalkerIdleTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSwordWalkerIdleTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker Draw"))
struct TERENEMY_API FSwordWalkerDrawTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSwordWalkerDrawTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker Approach"))
struct TERENEMY_API FSwordWalkerApproachTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSwordWalkerApproachTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker Chase"))
struct TERENEMY_API FSwordWalkerChaseTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSwordWalkerChaseTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker Attack"))
struct TERENEMY_API FSwordWalkerAttackTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSwordWalkerAttackTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker Dodge"))
struct TERENEMY_API FSwordWalkerDodgeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSwordWalkerDodgeTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker BackStep"))
struct TERENEMY_API FSwordWalkerBackStepTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSwordWalkerBackStepTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker Strafe"))
struct TERENEMY_API FSwordWalkerStrafeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSwordWalkerStrafeTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker Decide Approach or Strafe"))
struct TERENEMY_API FSwordWalkerDecideApproachOrStrafeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSwordWalkerDecideApproachOrStrafeTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker Hit Reacting"))
struct TERENEMY_API FSwordWalkerHitReactingTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSwordWalkerHitReactingTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker Sheathe"))
struct TERENEMY_API FSwordWalkerSheatheTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker Return Home"))
struct TERENEMY_API FSwordWalkerReturnHomeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSwordWalkerReturnHomeTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};