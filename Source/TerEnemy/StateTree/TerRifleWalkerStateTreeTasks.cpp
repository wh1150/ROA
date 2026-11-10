#include "TerRifleWalkerStateTreeTasks.h"
#include "Controller/TerRifleWalkerAIController.h"
#include "Character/TerCharacter.h"
#include "StateTreeExecutionContext.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Character/TerRifleWalkerCharacter.h"

FRifleWalkerMoveToAttackPositionTask::FRifleWalkerMoveToAttackPositionTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FRifleWalkerMoveToAttackPositionTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FRifleWalkerTaskInstanceData& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerRifleWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	ATerRifleWalkerCharacter* Enemy = Cast<ATerRifleWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartMoveToAttackPosition()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

void FRifleWalkerMoveToAttackPositionTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FRifleWalkerTaskInstanceData& Data = Context.GetInstanceData(*this);
	if (IsValid(Data.AIController)) Data.AIController->StopMoveToAttackPosition();
}

FRifleWalkerFire::FRifleWalkerFire()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FRifleWalkerFire::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FRifleWalkerTaskInstanceData& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerRifleWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	Data.Enemy = Data.AIController->GetRifleEnemy();
	ATerRifleWalkerCharacter* Enemy = Data.Enemy;
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	if (!Enemy->StartAttack()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

void FRifleWalkerFire::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FRifleWalkerTaskInstanceData& Data = Context.GetInstanceData(*this);
	if (IsValid(Data.Enemy)) Data.Enemy->CancelCombatAbilities();
}
