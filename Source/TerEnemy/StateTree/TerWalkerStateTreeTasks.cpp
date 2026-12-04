#include "TerWalkerStateTreeTasks.h"
#include "Controller/TerWalkerAIController.h"
#include "Character/TerWalkerCharacter.h"
#include "Character/TerCharacter.h"
#include "StateTreeExecutionContext.h"
#include "Combat/TerEnemyCombatComponent.h"

FWalkerIdleTask::FWalkerIdleTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerIdleTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	Data.AIController->TryReacquirePerceivedPlayer();
	if (IsValid(Data.AIController->TargetPlayer)) return EStateTreeRunStatus::Succeeded;

	// 미발견 동안 배회 또는 순찰
	Data.AIController->StartIdleMovement();
	return EStateTreeRunStatus::Running;
}

void FWalkerIdleTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (IsValid(Data.AIController)) Data.AIController->StopIdleMovement();
}

FWalkerDodgeTask::FWalkerDodgeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerDodgeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;

	if (!Enemy->StartDodge()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FWalkerHitReactingTask::FWalkerHitReactingTask()
{
	bShouldCallTick = true;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerHitReactingTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	Data.Enemy = Data.AIController->ControlledEnemy;
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;
	
	Data.AIController->CancelCombatMovement();
	return Tick(Context, 0.0f);
}

EStateTreeRunStatus FWalkerHitReactingTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Context.GetOwner()) || !IsValid(Data.AIController) || !IsValid(Data.Enemy)
		|| !IsValid(Data.Enemy->CombatComponent)) return EStateTreeRunStatus::Failed;

	return Data.Enemy->CombatComponent->IsReacting() ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

FWalkerReturnHomeTask::FWalkerReturnHomeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerReturnHomeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->ReturnHome()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FWalkerTurnToInitTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	Data.Enemy = Cast<ATerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;

	// 배회·순찰하는 개체는 첫 방향으로 돌 필요 없이 Idle 로 넘어간다.
	if (Data.AIController->UsesIdleMovement()) return EStateTreeRunStatus::Succeeded;

	if (!Data.Enemy->StartTurn(Data.Enemy->HomeRotation.Yaw)) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

// StartTurn 이후 초기 회전값으로 회전 보정
EStateTreeRunStatus FWalkerTurnToInitTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;

	// 회전 중 재감지된 타깃은 Idle의 완료 전이를 통해 전투에 재진입한다.
	if (IsValid(Data.AIController->TargetPlayer)) return EStateTreeRunStatus::Succeeded;

	if (Data.Enemy->bTurnMontageInterrupted)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (!Data.Enemy->UpdateTurnToYaw(DeltaTime)) return EStateTreeRunStatus::Running;
	Data.AIController->TryReacquirePerceivedPlayer();
	return EStateTreeRunStatus::Succeeded;
}
