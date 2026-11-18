#include "TerAssaultRifleWalkerStateTreeTasks.h"
#include "Controller/TerAssaultRifleWalkerAIController.h"
#include "Character/TerCharacter.h"
#include "StateTreeExecutionContext.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"

FAssaultRifleWalkerMoveToAttackPositionTask::FAssaultRifleWalkerMoveToAttackPositionTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FAssaultRifleWalkerMoveToAttackPositionTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FAssaultRifleWalkerTaskInstanceData& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerAssaultRifleWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	ATerAssaultRifleWalkerCharacter* Enemy = Cast<ATerAssaultRifleWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartMoveToAttackPosition()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

void FAssaultRifleWalkerMoveToAttackPositionTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FAssaultRifleWalkerTaskInstanceData& Data = Context.GetInstanceData(*this);
	if (IsValid(Data.AIController)) Data.AIController->StopMoveToAttackPosition();
}

FAssaultRifleWalkerFire::FAssaultRifleWalkerFire()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FAssaultRifleWalkerFire::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FAssaultRifleWalkerTaskInstanceData& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerAssaultRifleWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	Data.Enemy = Data.AIController->GetAssaultRifleWalkerCharacter();
	ATerAssaultRifleWalkerCharacter* Enemy = Data.Enemy;
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	if (!Enemy->StartAttack()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

void FAssaultRifleWalkerFire::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FAssaultRifleWalkerTaskInstanceData& Data = Context.GetInstanceData(*this);
	if (IsValid(Data.Enemy)) Data.Enemy->CancelCombatAbilities();
}
