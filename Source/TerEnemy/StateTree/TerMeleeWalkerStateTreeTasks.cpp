#include "TerMeleeWalkerStateTreeTasks.h"
#include "Controller/TerMeleeWalkerAIController.h"
#include "Character/TerCharacter.h"
#include "StateTreeExecutionContext.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Character/TerMeleeWalkerCharacter.h"

FSwordWalkerDrawTask::FSwordWalkerDrawTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSwordWalkerDrawTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	ATerMeleeWalkerCharacter* Enemy = Cast<ATerMeleeWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy) || !IsValid(Enemy->TargetPlayer)) return EStateTreeRunStatus::Failed;

	Data.AIController->StopMovement();

	const FVector ToPlayer = Enemy->TargetPlayer->GetActorLocation() - Enemy->GetActorLocation();

	if (!Enemy->StartTurn(ToPlayer.Rotation().Yaw)) return EStateTreeRunStatus::Failed;
	if (!Enemy->StartDraw()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FMeleeWalkerApproachTask::FMeleeWalkerApproachTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FMeleeWalkerApproachTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	ATerMeleeWalkerCharacter* Enemy = Cast<ATerMeleeWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;

	if (!Enemy->SelectAttackMontage()) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartApproach()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FMeleeWalkerChaseTask::FMeleeWalkerChaseTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FMeleeWalkerChaseTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartChase()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FMeleeWalkerAttackTask::FMeleeWalkerAttackTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FMeleeWalkerAttackTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	ATerMeleeWalkerCharacter* Enemy = Cast<ATerMeleeWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;

	if (!Enemy->StartAttack()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FMeleeWalkerBackStepTask::FMeleeWalkerBackStepTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FMeleeWalkerBackStepTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartBackStep()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FMeleeWalkerStrafeTask::FMeleeWalkerStrafeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FMeleeWalkerStrafeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartStrafe()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FMeleeWalkerDecideApproachOrStrafeTask::FMeleeWalkerDecideApproachOrStrafeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FMeleeWalkerDecideApproachOrStrafeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->DecideAndRequestApproachOrStrafe()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FSwordWalkerSheatheTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	Data.Enemy = Cast<ATerMeleeWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;

	if (!Data.Enemy->StartTurn(Data.Enemy->HomeRotation.Yaw)) return EStateTreeRunStatus::Failed;
	if (!Data.Enemy->StartSheathe()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

// StartTurn 이후 초기 회전값으로 회전 보정
EStateTreeRunStatus FSwordWalkerSheatheTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;
	if (Data.Enemy->bTurnMontageInterrupted) return EStateTreeRunStatus::Failed;

	// 회전 몽타주가 끝날 때까지 루트모션에 회전을 맡긴다.
	if (!Data.Enemy->bTurnMontageEnded) return EStateTreeRunStatus::Running;

	// 몽타주 종료 후 남은 각도만 보정한다.
	const bool bRotationFinished = Data.Enemy->UpdateTurnToYaw(DeltaTime);
	return bRotationFinished && !Data.Enemy->bDrawn ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

FSpearWalkerChargeAttackTask::FSpearWalkerChargeAttackTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSpearWalkerChargeAttackTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	Data.Enemy = Cast<ATerMeleeWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;
	Data.AIController->CancelCombatMovement();
	if (!Data.Enemy->StartCharge()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}
