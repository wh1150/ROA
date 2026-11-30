#pragma once

#include "CoreMinimal.h"
#include "StateTreeTaskBase.h"
#include "TerMinigunWalkerStateTreeTasks.generated.h"

class ATerMinigunWalkerCharacter;
class ATerMinigunWalkerAIController;

USTRUCT()
struct FMinigunWalkerTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ATerMinigunWalkerAIController> AIController;

	UPROPERTY()
	TObjectPtr<ATerMinigunWalkerCharacter> Enemy;
};

USTRUCT()
struct FMinigunWalkerRepositionInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ATerMinigunWalkerAIController> AIController;

	UPROPERTY()
	TObjectPtr<ATerMinigunWalkerCharacter> Enemy;

	// 켜면 과열 뒤 거리(OverheatRepositionDistance), 끄면 열 80% 뒤 거리(HeatVentRepositionDistance)
	UPROPERTY(EditAnywhere, Category="Parameter")
	bool bAfterOverheat = false;
};

/** 미발견. 배치 위치 주변을 무작위로 걷고 서기를 반복한다. 타깃이 생기면 성공. */
USTRUCT(meta=(DisplayName="Minigun Walker Patrol"))
struct TERENEMY_API FMinigunWalkerPatrolTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FMinigunWalkerPatrolTask();

	using FInstanceDataType = FMinigunWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/** 사격 거리 안이고 총구에서 플레이어가 보이며 과열 잠금이 아니면 성공. 아니면 플레이어 쪽으로 걷는다. */
USTRUCT(meta=(DisplayName="Minigun Walker Move To Fire Position"))
struct TERENEMY_API FMinigunWalkerMoveToFirePositionTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FMinigunWalkerMoveToFirePositionTask();

	using FInstanceDataType = FMinigunWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/**
 * 사격 GA 실행. 이동하지 않는다. 끝은 GA 가 보내는 이벤트로 전이한다:
 * Minigun.HeatVent(80%) / Minigun.Overheated(100%) / TargetLost / AttackFinished / AttackFailed.
 */
USTRUCT(meta=(DisplayName="Minigun Walker Fire"))
struct TERENEMY_API FMinigunWalkerFireTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FMinigunWalkerFireTask();

	using FInstanceDataType = FMinigunWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/** 밀치기(연속 피격에 캐릭터가 시작, Minigun.ShoveStarted 이벤트)가 끝날 때까지 기다린다. 끝나면 성공. */
USTRUCT(meta=(DisplayName="Minigun Walker Shove"))
struct TERENEMY_API FMinigunWalkerShoveTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FMinigunWalkerShoveTask();

	using FInstanceDataType = FMinigunWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};

/** 플레이어를 보며 옆으로 몇 m 옮긴다. 도착(또는 갈 곳 없음)하고 과열 잠금이 풀리면 성공. */
USTRUCT(meta=(DisplayName="Minigun Walker Reposition"))
struct TERENEMY_API FMinigunWalkerRepositionTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FMinigunWalkerRepositionTask();

	using FInstanceDataType = FMinigunWalkerRepositionInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
