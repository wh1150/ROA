#pragma once

#include "CoreMinimal.h"
#include "StateTreeTaskBase.h"
#include "TerMeleeWalkerStateTreeTasks.generated.h"

class ATeMeleerWalkerCharacter;
class ATerMeleeWalkerAIController;

USTRUCT()
struct FTaskInstanceData
{
	GENERATED_BODY()
	
	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ATerMeleeWalkerAIController> AIController;
	
	UPROPERTY()
	TObjectPtr<ATeMeleerWalkerCharacter> Enemy;
};

USTRUCT(meta=(DisplayName="Walker Idle"))
struct TERENEMY_API FWalkerIdleTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FWalkerIdleTask();
	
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

USTRUCT(meta=(DisplayName="Walker Approach"))
struct TERENEMY_API FWalkerApproachTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FWalkerApproachTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Walker Chase"))
struct TERENEMY_API FWalkerChaseTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FWalkerChaseTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Walker Attack"))
struct TERENEMY_API FWalkerAttackTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FWalkerAttackTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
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

USTRUCT(meta=(DisplayName="Walker BackStep"))
struct TERENEMY_API FWalkerBackStepTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FWalkerBackStepTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Walker Strafe"))
struct TERENEMY_API FWalkerStrafeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FWalkerStrafeTask();
	
	using FInstanceDataType = FTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Walker Decide Approach or Strafe"))
struct TERENEMY_API FWalkerDecideApproachOrStrafeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FWalkerDecideApproachOrStrafeTask();
	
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

USTRUCT(meta=(DisplayName="Sword Walker Sheathe"))
struct TERENEMY_API FSwordWalkerSheatheTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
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

USTRUCT(meta=(DisplayName="Spear Walker Charge Attack"))
struct TERENEMY_API FSpearWalkerChargeAttackTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	
	FSpearWalkerChargeAttackTask();
	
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