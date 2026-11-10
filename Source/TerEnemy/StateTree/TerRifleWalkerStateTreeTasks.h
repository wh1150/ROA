#pragma once

#include "CoreMinimal.h"
#include "StateTreeTaskBase.h"
#include "TerRifleWalkerStateTreeTasks.generated.h"

class ATerRifleWalkerCharacter;
class ATerRifleWalkerAIController;

USTRUCT()
struct FRifleWalkerTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ATerRifleWalkerAIController> AIController;

	UPROPERTY()
	TObjectPtr<ATerRifleWalkerCharacter> Enemy;
};

USTRUCT(meta=(DisplayName="Rifle Walker Move To Attack Position"))
struct TERENEMY_API FRifleWalkerMoveToAttackPositionTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FRifleWalkerMoveToAttackPositionTask();

	using FInstanceDataType = FRifleWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Rifle Walker Fire"))
struct TERENEMY_API FRifleWalkerFire : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FRifleWalkerFire();

	using FInstanceDataType = FRifleWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
