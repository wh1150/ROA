#pragma once

#include "CoreMinimal.h"
#include "StateTreeTaskBase.h"
#include "TerMeleeWalkerStateTreeTasks.generated.h"

class ATerMeleeWalkerCharacter;
class ATerMeleeWalkerAIController;

USTRUCT()
struct FMeleeWalkerTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ATerMeleeWalkerAIController> AIController;

	UPROPERTY()
	TObjectPtr<ATerMeleeWalkerCharacter> Enemy;
};

USTRUCT(meta=(DisplayName="Sword Walker Draw"))
struct TERENEMY_API FSwordWalkerDrawTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FSwordWalkerDrawTask();

	using FInstanceDataType = FMeleeWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Melee Walker Approach"))
struct TERENEMY_API FMeleeWalkerApproachTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FMeleeWalkerApproachTask();

	using FInstanceDataType = FMeleeWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Melee Walker Chase"))
struct TERENEMY_API FMeleeWalkerChaseTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FMeleeWalkerChaseTask();

	using FInstanceDataType = FMeleeWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Melee Walker Attack"))
struct TERENEMY_API FMeleeWalkerAttackTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FMeleeWalkerAttackTask();

	using FInstanceDataType = FMeleeWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Melee Walker BackStep"))
struct TERENEMY_API FMeleeWalkerBackStepTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FMeleeWalkerBackStepTask();

	using FInstanceDataType = FMeleeWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Melee Walker Strafe"))
struct TERENEMY_API FMeleeWalkerStrafeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FMeleeWalkerStrafeTask();

	using FInstanceDataType = FMeleeWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Melee Walker Decide Approach or Strafe"))
struct TERENEMY_API FMeleeWalkerDecideApproachOrStrafeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FMeleeWalkerDecideApproachOrStrafeTask();

	using FInstanceDataType = FMeleeWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Sword Walker Sheathe"))
struct TERENEMY_API FSwordWalkerSheatheTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FMeleeWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};

USTRUCT(meta=(DisplayName="Spear Walker Charge Attack"))
struct TERENEMY_API FSpearWalkerChargeAttackTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FSpearWalkerChargeAttackTask();

	using FInstanceDataType = FMeleeWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
