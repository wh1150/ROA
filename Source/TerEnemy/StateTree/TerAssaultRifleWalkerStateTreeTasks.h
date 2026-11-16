#pragma once

#include "CoreMinimal.h"
#include "StateTreeTaskBase.h"
#include "TerAssaultRifleWalkerStateTreeTasks.generated.h"

class ATerAssaultRifleWalkerCharacter;
class ATerAssaultRifleWalkerAIController;

USTRUCT()
struct FAssaultRifleWalkerTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ATerAssaultRifleWalkerAIController> AIController;

	UPROPERTY()
	TObjectPtr<ATerAssaultRifleWalkerCharacter> Enemy;
};

USTRUCT(meta=(DisplayName="Assault Rifle Walker Move To Attack Position"))
struct TERENEMY_API FAssaultRifleWalkerMoveToAttackPositionTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FAssaultRifleWalkerMoveToAttackPositionTask();

	using FInstanceDataType = FAssaultRifleWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT(meta=(DisplayName="Assault Rifle Walker Fire"))
struct TERENEMY_API FAssaultRifleWalkerFire : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FAssaultRifleWalkerFire();

	using FInstanceDataType = FAssaultRifleWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
