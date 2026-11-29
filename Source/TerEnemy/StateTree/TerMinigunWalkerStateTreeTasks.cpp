#include "TerMinigunWalkerStateTreeTasks.h"
#include "Character/TerCharacter.h"
#include "Character/TerMinigunWalkerCharacter.h"
#include "Controller/TerMinigunWalkerAIController.h"
#include "StateTreeExecutionContext.h"

namespace TerMinigunStateTreePrivate
{
	template <typename TData>
	bool InitInstanceData(FStateTreeExecutionContext& Context, TData& Data)
	{
		Data.AIController = Cast<ATerMinigunWalkerAIController>(Context.GetOwner());
		Data.Enemy = IsValid(Data.AIController) ? Data.AIController->GetMinigunEnemy() : nullptr;
		return IsValid(Data.Enemy);
	}
}

// ---------------- Patrol ----------------

FMinigunWalkerPatrolTask::FMinigunWalkerPatrolTask()
{
	bShouldCallTick = true;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FMinigunWalkerPatrolTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!TerMinigunStateTreePrivate::InitInstanceData(Context, Data)) return EStateTreeRunStatus::Failed;

	Data.AIController->TryReacquirePerceivedPlayer();
	if (IsValid(Data.AIController->TargetPlayer)) return EStateTreeRunStatus::Succeeded;

	Data.AIController->StartPatrol();
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FMinigunWalkerPatrolTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	return IsValid(Data.AIController->TargetPlayer) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FMinigunWalkerPatrolTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (IsValid(Data.AIController)) Data.AIController->StopPatrol();
}

// ---------------- Move To Fire Position ----------------

FMinigunWalkerMoveToFirePositionTask::FMinigunWalkerMoveToFirePositionTask()
{
	bShouldCallTick = true;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FMinigunWalkerMoveToFirePositionTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!TerMinigunStateTreePrivate::InitInstanceData(Context, Data)) return EStateTreeRunStatus::Failed;
	if (!IsValid(Data.AIController->TargetPlayer)) return EStateTreeRunStatus::Failed;

	Data.AIController->StartMoveToFirePosition();
	return Data.AIController->IsFirePositionReached() ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FMinigunWalkerMoveToFirePositionTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Data.AIController) || !IsValid(Data.AIController->TargetPlayer)) return EStateTreeRunStatus::Failed;
	return Data.AIController->IsFirePositionReached() ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FMinigunWalkerMoveToFirePositionTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (IsValid(Data.AIController)) Data.AIController->StopMoveToFirePosition();
}

// ---------------- Fire ----------------

FMinigunWalkerFireTask::FMinigunWalkerFireTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FMinigunWalkerFireTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!TerMinigunStateTreePrivate::InitInstanceData(Context, Data)) return EStateTreeRunStatus::Failed;

	// 사격 중에는 움직이지 않는다.
	Data.AIController->CancelCombatMovement();
	if (!Data.Enemy->StartAttack()) return EStateTreeRunStatus::Failed;
	return EStateTreeRunStatus::Running;
}

void FMinigunWalkerFireTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (IsValid(Data.Enemy)) Data.Enemy->CancelCombatAbilities();
}

// ---------------- Shove ----------------

FMinigunWalkerShoveTask::FMinigunWalkerShoveTask()
{
	bShouldCallTick = true;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FMinigunWalkerShoveTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!TerMinigunStateTreePrivate::InitInstanceData(Context, Data)) return EStateTreeRunStatus::Failed;
	return Data.Enemy->IsShoving() ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

EStateTreeRunStatus FMinigunWalkerShoveTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;
	return Data.Enemy->IsShoving() ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

// ---------------- Reposition ----------------

FMinigunWalkerRepositionTask::FMinigunWalkerRepositionTask()
{
	bShouldCallTick = true;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FMinigunWalkerRepositionTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!TerMinigunStateTreePrivate::InitInstanceData(Context, Data)) return EStateTreeRunStatus::Failed;

	const FVector2D Distance = Data.bAfterOverheat ? Data.Enemy->OverheatRepositionDistance : Data.Enemy->HeatVentRepositionDistance;
	Data.AIController->StartReposition(Distance.X, Distance.Y);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FMinigunWalkerRepositionTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Data.AIController) || !IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;
	if (Data.AIController->IsRepositioning() || Data.Enemy->IsOverheatLocked()) return EStateTreeRunStatus::Running;
	return EStateTreeRunStatus::Succeeded;
}

void FMinigunWalkerRepositionTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (IsValid(Data.AIController)) Data.AIController->StopReposition();
}
