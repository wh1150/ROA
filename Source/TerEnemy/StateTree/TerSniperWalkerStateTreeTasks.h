#pragma once

#include "CoreMinimal.h"
#include "StateTreeTaskBase.h"
#include "TerSniperWalkerStateTreeTasks.generated.h"

class ATerSniperRifleWalkerCharacter;
class ATerSniperWalkerAIController;

USTRUCT()
struct FSniperWalkerTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Context")
	TObjectPtr<ATerSniperWalkerAIController> AIController;

	UPROPERTY()
	TObjectPtr<ATerSniperRifleWalkerCharacter> Enemy;
};

/** 미발견 상태. 배치 정면 기준 랜덤 각도로 상체만 돌린다. 발견은 컨트롤러의 TargetSpotted 이벤트로 전이한다. */
USTRUCT(meta=(DisplayName="Sniper Walker Search"))
struct TERENEMY_API FSniperWalkerSearchTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FSniperWalkerSearchTask();

	using FInstanceDataType = FSniperWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};

/** 발견 상태. 공격 GA 가 조준·경고·격발을 맡고, 놓치면 TargetLost 를 보낸다. */
USTRUCT(meta=(DisplayName="Sniper Walker Engage"))
struct TERENEMY_API FSniperWalkerEngageTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FSniperWalkerEngageTask();

	using FInstanceDataType = FSniperWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/** 미발견 상태로 돌아가기 전 Turn 애니로 초기 배치 정면을 바라보고 상체도 정면으로 돌린다. */
USTRUCT(meta=(DisplayName="Sniper Walker Turn To Home"))
struct TERENEMY_API FSniperWalkerTurnToHomeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	FSniperWalkerTurnToHomeTask();

	using FInstanceDataType = FSniperWalkerTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};
