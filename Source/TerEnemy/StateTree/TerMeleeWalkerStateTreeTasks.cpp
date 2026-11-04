#include "TerMeleeWalkerStateTreeTasks.h"
#include "Controller/TerMeleeWalkerAIController.h"
#include "Character/TerCharacter.h"
#include "StateTreeExecutionContext.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Character/TeMeleerWalkerCharacter.h"
#include "Combat/TerEnemyCombatComponent.h"

FWalkerIdleTask::FWalkerIdleTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerIdleTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	return IsValid(Data.AIController->TargetPlayer) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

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
	
	ATeMeleerWalkerCharacter* Enemy = Cast<ATeMeleerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	
	Data.AIController->StopMovement();
	
	const FVector ToPlayer = Enemy->TargetPlayer->GetActorLocation() - Enemy->GetActorLocation();
	
	if (!Enemy->StartTurn(ToPlayer.Rotation().Yaw)) return EStateTreeRunStatus::Failed;
	if (!Enemy->StartDraw()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FWalkerApproachTask::FWalkerApproachTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerApproachTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	
	ATeMeleerWalkerCharacter* Enemy = Cast<ATeMeleerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	
	if (!Enemy->SelectAttackMontage()) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartApproach()) return EStateTreeRunStatus::Failed;
	
	return EStateTreeRunStatus::Running;
}

FWalkerChaseTask::FWalkerChaseTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerChaseTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartChase()) return EStateTreeRunStatus::Failed;
	
	return EStateTreeRunStatus::Running;
}

FWalkerAttackTask::FWalkerAttackTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerAttackTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	
	ATeMeleerWalkerCharacter* Enemy = Cast<ATeMeleerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	
	if (!Enemy->StartAttack()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FWalkerDodgeTask::FWalkerDodgeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerDodgeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	
	ATeMeleerWalkerCharacter* Enemy = Cast<ATeMeleerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	
	if (!Enemy->StartDodge()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FWalkerBackStepTask::FWalkerBackStepTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerBackStepTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartBackStep()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FWalkerStrafeTask::FWalkerStrafeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerStrafeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartStrafe()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FWalkerDecideApproachOrStrafeTask::FWalkerDecideApproachOrStrafeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerDecideApproachOrStrafeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->DecideAndRequestApproachOrStrafe()) return EStateTreeRunStatus::Failed;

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
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	Data.Enemy = Cast<ATeMeleerWalkerCharacter>(Data.AIController->ControlledEnemy);
	return Tick(Context, 0.0f);
}

EStateTreeRunStatus FWalkerHitReactingTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Context.GetOwner()) || !IsValid(Data.AIController)
		|| !IsValid(Data.Enemy) || !IsValid(Data.Enemy->CombatComponent)) return EStateTreeRunStatus::Failed;

	return Data.Enemy->CombatComponent->IsReacting() ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

EStateTreeRunStatus FSwordWalkerSheatheTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	
	Data.Enemy = Cast<ATeMeleerWalkerCharacter>(Data.AIController->ControlledEnemy);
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

FWalkerReturnHomeTask::FWalkerReturnHomeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FWalkerReturnHomeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->ReturnHome()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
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
	
	Data.Enemy = Cast<ATeMeleerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;
	Data.AIController->CancelCombatMovement();
	if (!Data.Enemy->StartCharge()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FWalkerTurnToInitTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerMeleeWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	
	Data.Enemy = Cast<ATeMeleerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;
	
	if (!Data.Enemy->StartTurn(Data.Enemy->HomeRotation.Yaw)) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

// StartTurn 이후 초기 회전값으로 회전 보정
EStateTreeRunStatus FWalkerTurnToInitTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;
	
	if (Data.Enemy->bTurnMontageInterrupted)
	{
		return EStateTreeRunStatus::Failed;
	}

	return Data.Enemy->UpdateTurnToYaw(DeltaTime) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}
