#include "TerSwordWalkerStateTreeTasks.h"
#include "Controller/TerWalkerAIController.h"
#include "Character/TerCharacter.h"
#include "StateTreeExecutionContext.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Character/TerWalkerCharacter.h"
#include "Combat/TerEnemyCombatComponent.h"

FSwordWalkerIdleTask::FSwordWalkerIdleTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSwordWalkerIdleTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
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
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	
	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	
	Data.AIController->StopMovement();
	
	const FVector ToPlayer = Enemy->TargetPlayer->GetActorLocation() - Enemy->GetActorLocation();
	
	if (!Enemy->StartTurn(ToPlayer.Rotation().Yaw)) return EStateTreeRunStatus::Failed;
	if (!Enemy->StartDraw()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FSwordWalkerApproachTask::FSwordWalkerApproachTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSwordWalkerApproachTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	
	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	
	if (!Enemy->SelectAttackMontage()) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartApproach()) return EStateTreeRunStatus::Failed;
	
	return EStateTreeRunStatus::Running;
}

FSwordWalkerChaseTask::FSwordWalkerChaseTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSwordWalkerChaseTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartChase()) return EStateTreeRunStatus::Failed;
	
	return EStateTreeRunStatus::Running;
}

FSwordWalkerAttackTask::FSwordWalkerAttackTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSwordWalkerAttackTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	
	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	
	if (!Enemy->StartAttack()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FSwordWalkerDodgeTask::FSwordWalkerDodgeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSwordWalkerDodgeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	
	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Enemy)) return EStateTreeRunStatus::Failed;
	
	if (!Enemy->StartDodge()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FSwordWalkerBackStepTask::FSwordWalkerBackStepTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSwordWalkerBackStepTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartBackStep()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FSwordWalkerStrafeTask::FSwordWalkerStrafeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSwordWalkerStrafeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->StartStrafe()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FSwordWalkerDecideApproachOrStrafeTask::FSwordWalkerDecideApproachOrStrafeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSwordWalkerDecideApproachOrStrafeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->DecideAndRequestApproachOrStrafe()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

FSwordWalkerHitReactingTask::FSwordWalkerHitReactingTask()
{
	bShouldCallTick = true;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSwordWalkerHitReactingTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;

	Data.Enemy = Cast<ATerWalkerCharacter>(Data.AIController->ControlledEnemy);
	return Tick(Context, 0.0f);
}

EStateTreeRunStatus FSwordWalkerHitReactingTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Context.GetOwner()) || !IsValid(Data.AIController)
		|| !IsValid(Data.Enemy) || !IsValid(Data.Enemy->CombatComponent)) return EStateTreeRunStatus::Failed;

	return Data.Enemy->CombatComponent->IsReacting() ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

EStateTreeRunStatus FSwordWalkerSheatheTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	
	Data.Enemy = Cast<ATerWalkerCharacter>(Data.AIController->ControlledEnemy);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;
	
	if (!Data.Enemy->StartTurn(Data.Enemy->HomeRotation.Yaw)) return EStateTreeRunStatus::Failed;
	if (!Data.Enemy->StartSheathe()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}

// 납도하면서 초기 회전값으로 회전
EStateTreeRunStatus FSwordWalkerSheatheTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!IsValid(Data.Enemy)) return EStateTreeRunStatus::Failed;
	
	if (!Data.Enemy->bTurnMontageEnded)
	{
		return EStateTreeRunStatus::Running;
	}
	
	const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(Data.Enemy->GetActorRotation().Yaw, Data.Enemy->HomeRotation.Yaw));
	const bool bRotationFinished = YawError <= 1.f;
	if (!bRotationFinished)
	{
		const FRotator CurrentRotation = Data.Enemy->GetActorRotation();
		const FRotator TargetRotation = FMath::RInterpConstantTo(CurrentRotation, Data.Enemy->HomeRotation, DeltaTime, 90.f);
		const FRotator NewRotation(0.f, TargetRotation.Yaw, 0.f);
		Data.Enemy->SetActorRotation(NewRotation);
	}

	return bRotationFinished && !Data.Enemy->bDrawn ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

FSwordWalkerReturnHomeTask::FSwordWalkerReturnHomeTask()
{
	bShouldCallTick = false;
	bShouldCallTickOnlyOnEvents = false;
}

EStateTreeRunStatus FSwordWalkerReturnHomeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AIController = Cast<ATerWalkerAIController>(Context.GetOwner());
	if (!IsValid(Data.AIController)) return EStateTreeRunStatus::Failed;
	if (!Data.AIController->ReturnHome()) return EStateTreeRunStatus::Failed;

	return EStateTreeRunStatus::Running;
}