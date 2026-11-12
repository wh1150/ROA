#include "TerSniperWalkerStateTreeTasks.h"
#include "Character/TerSniperRifleWalkerCharacter.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Controller/TerSniperWalkerAIController.h"
#include "StateTreeExecutionContext.h"

namespace TerSniperStateTreePrivate
{
	bool InitInstanceData(FStateTreeExecutionContext& Context, FSniperWalkerTaskInstanceData& Data)
	{
		Data.AIController = Cast<ATerSniperWalkerAIController>(Context.GetOwner());
		Data.Enemy = IsValid(Data.AIController) ? Data.AIController->GetSniperEnemy() : nullptr;
		return IsValid(Data.Enemy);
	}
}

FSniperWalkerSearchTask::FSniperWalkerSearchTask()
{
	bShouldCallTick = true;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSniperWalkerSearchTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!TerSniperStateTreePrivate::InitInstanceData(Context, Data)) return EStateTreeRunStatus::Failed;

	Data.Enemy->BeginSearchAim(false);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FSniperWalkerSearchTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;

	if (!Data.Enemy->CombatComponent->IsReacting()) Data.Enemy->TickSearchAim(DeltaTime);
	return EStateTreeRunStatus::Running;
}

FSniperWalkerEngageTask::FSniperWalkerEngageTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSniperWalkerEngageTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!TerSniperStateTreePrivate::InitInstanceData(Context, Data)) return EStateTreeRunStatus::Failed;
	if (!Data.Enemy->StartAttack()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

void FSniperWalkerEngageTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (IsValid(Data.Enemy)) Data.Enemy->CancelCombatAbilities();
}

FSniperWalkerTurnToHomeTask::FSniperWalkerTurnToHomeTask()
{
	bShouldCallTick = true;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSniperWalkerTurnToHomeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!TerSniperStateTreePrivate::InitInstanceData(Context, Data)) return EStateTreeRunStatus::Failed;

	// 플레이어 사망 후 복귀 요청으로 들어온 경우 타깃을 놓는다.
	if (Data.Enemy->bPlayerDead) Data.AIController->ReleaseCombatTarget();

	Data.Enemy->BeginSearchAim(true);
	const float DeltaYaw = FMath::FindDeltaAngleDegrees(Data.Enemy->GetActorRotation().Yaw, Data.Enemy->HomeRotation.Yaw);
	if (FMath::Abs(DeltaYaw) > Data.Enemy->MinHomeTurnAngle)
	{
		Data.Enemy->TryTurnTowardYaw(Data.Enemy->HomeRotation.Yaw);
	}
	return EStateTreeRunStatus::Running;
}

// Turn 애니가 끝난 뒤 남은 각도를 초기 회전값으로 보정한다.
EStateTreeRunStatus FSniperWalkerTurnToHomeTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;

	Data.Enemy->TickSearchAim(DeltaTime);
	if (Data.Enemy->bTurning) return EStateTreeRunStatus::Running;
	return Data.Enemy->UpdateTurnToYaw(DeltaTime) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}
