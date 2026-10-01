#pragma once

#include "StateTreeTaskBase.h"
#include "GameplayAbilitySpec.h"
#include "BossStateTreeTasks.generated.h"

class ABossAIController;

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
