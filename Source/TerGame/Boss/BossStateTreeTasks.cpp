#include "Boss/BossStateTreeTasks.h"

#include "Boss/BossAIController.h"
#include "Boss/BossBaseCharacter.h"
#include "AbilitySystemComponent.h"
#include "StateTreeExecutionContext.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"

EStateTreeRunStatus FBossDecideTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.AIController) { return EStateTreeRunStatus::Failed; }
	Data.AIController->DecideNextAction(true);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBossDecideTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.AIController) { return EStateTreeRunStatus::Failed; }
	Data.AIController->DecideNextAction();
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBossSpacingTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.Elapsed = 0.0f;
	Data.RepathElapsed = Data.RepathInterval;
	Data.bMoveRequested = false;
	return Tick(Context, 0.0f);
}

EStateTreeRunStatus FBossSpacingTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	ABossAIController* AI = Data.AIController;
	ABossBaseCharacter* Boss = AI ? Cast<ABossBaseCharacter>(AI->GetPawn()) : nullptr;
	if (!Boss || !IsValid(AI->TargetActor) || Boss->IsDead() || Boss->IsStaggered()) { return EStateTreeRunStatus::Failed; }
	AI->DecideNextAction();
	if (AI->GetDesiredAction() != EBossAction::Approach) { return EStateTreeRunStatus::Succeeded; }
	Data.Elapsed += DeltaTime;
	Data.RepathElapsed += DeltaTime;
	if (Data.Elapsed >= Data.Timeout)
	{
		AI->ClearPendingPattern(AI->DecisionInterval);
		AI->DecisionReason = TEXT("Spacing timed out");
		return EStateTreeRunStatus::Failed;
	}
	if (Data.bMoveRequested && AI->GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		AI->DecideNextAction(true);
		if (AI->GetDesiredAction() != EBossAction::Approach) { return EStateTreeRunStatus::Succeeded; }
		AI->ClearPendingPattern(AI->DecisionInterval);
		AI->DecisionReason = TEXT("Path ended before attack distance");
		return EStateTreeRunStatus::Failed;
	}
	if (Data.RepathElapsed < Data.RepathInterval) { return EStateTreeRunStatus::Running; }
	Data.RepathElapsed = 0.0f;
	const FVector Direction = (AI->TargetActor->GetActorLocation() - Boss->GetActorLocation()).GetSafeNormal2D();
	const FVector Goal = AI->TargetActor->GetActorLocation() - Direction * AI->GetSpacingDistance(Data.StopMargin);
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Boss->GetWorld());
	FNavLocation Projected;
	if (!Nav || !Nav->ProjectPointToNavigation(Goal, Projected, FVector(100, 100, 500), &Boss->GetNavAgentPropertiesRef())
		|| FVector::DistSquared2D(Goal, Projected.Location) > FMath::Square(100.0f))
	{
		AI->ClearPendingPattern(AI->DecisionInterval);
		AI->DecisionReason = TEXT("No navigable spacing goal");
		return EStateTreeRunStatus::Failed;
	}
	if (!Data.bMoveRequested || FVector::DistSquared2D(Projected.Location, Data.LastGoal) > FMath::Square(20.0f))
	{
		FAIMoveRequest Request(Projected.Location);
		Request.SetAcceptanceRadius(10.0f);
		Request.SetReachTestIncludesAgentRadius(false);
		Request.SetReachTestIncludesGoalRadius(false);
		Request.SetAllowPartialPath(false);
		if (AI->MoveTo(Request).Code == EPathFollowingRequestResult::Failed)
		{
			AI->ClearPendingPattern(AI->DecisionInterval);
			AI->DecisionReason = TEXT("Spacing path failed");
			return EStateTreeRunStatus::Failed;
		}
		Data.LastGoal = Projected.Location;
		Data.bMoveRequested = true;
	}
	return EStateTreeRunStatus::Running;
}

void FBossSpacingTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.AIController) { Data.AIController->StopMovement(); }
}

EStateTreeRunStatus FBossTurnToTargetTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	Data.bRotationPolicySaved = false;
	Data.ActiveTurnMontage = nullptr;
	Data.TurnElapsed = 0.0f;
	if (!Boss || !IsValid(Data.AIController->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.AIController->DecideNextAction(true);
	if (Data.AIController->GetDesiredAction() != EBossAction::TurnToTarget) { return EStateTreeRunStatus::Succeeded; }
	Data.AIController->StopMovement();
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	Data.bPreviousOrientRotationToMovement = Movement->bOrientRotationToMovement;
	Data.bPreviousUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
	Data.bPreviousUseControllerRotationYaw = Boss->bUseControllerRotationYaw;
	Data.bRotationPolicySaved = true;
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Boss->bUseControllerRotationYaw = false;

	// 작은 각도는 기존 회전으로 보정하고, 큰 각도는 발 돌리기 동작을 재생한다.
	Data.TurnStartYaw = Boss->GetActorRotation().Yaw;
	Data.TurnYawDelta = FMath::FindDeltaAngleDegrees(Data.TurnStartYaw,
		(Data.AIController->TargetActor->GetActorLocation() - Boss->GetActorLocation()).Rotation().Yaw);
	if (FMath::Abs(Data.TurnYawDelta) >= 45.0f)
	{
		const bool bTurnLeft = Data.TurnYawDelta < 0.0f;
		const bool bTurn180 = FMath::Abs(Data.TurnYawDelta) >= 135.0f;
		UAnimMontage* Montage = bTurn180
			? (bTurnLeft ? Data.AIController->Turn180LeftMontage.Get() : Data.AIController->Turn180RightMontage.Get())
			: (bTurnLeft ? Data.AIController->Turn90LeftMontage.Get() : Data.AIController->Turn90RightMontage.Get());
		if (UAnimInstance* AnimInstance = Boss->GetMesh()->GetAnimInstance(); AnimInstance && Montage)
		{
			Data.TurnDuration = AnimInstance->Montage_Play(Montage);
			if (Data.TurnDuration > 0.0f)
			{
				Data.ActiveTurnMontage = Montage;
			}
		}
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBossTurnToTargetTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (!Boss || !IsValid(Data.AIController->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		return EStateTreeRunStatus::Failed;
	}
	if (Data.ActiveTurnMontage)
	{
		// 도중에 타겟이 움직여도 선택한 동작을 유지한다. 완료 후 Evaluate에서 다시 판단한다.
		Data.TurnElapsed += DeltaTime;
		FRotator Rotation = Boss->GetActorRotation();
		Rotation.Yaw = Data.TurnStartYaw + Data.TurnYawDelta * FMath::Clamp(Data.TurnElapsed / Data.TurnDuration, 0.0f, 1.0f);
		Boss->SetActorRotation(Rotation);
		UAnimInstance* AnimInstance = Boss->GetMesh()->GetAnimInstance();
		return AnimInstance && AnimInstance->Montage_IsActive(Data.ActiveTurnMontage)
			? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
	}
	Data.AIController->TurnTowardsTarget(DeltaTime);
	// 타겟이 멀어진 경우도 판단 상태로 돌아가 접근을 다시 선택한다.
	return Data.AIController->GetDesiredAction() == EBossAction::TurnToTarget ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

void FBossTurnToTargetTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (Boss && Data.ActiveTurnMontage)
	{
		if (UAnimInstance* AnimInstance = Boss->GetMesh()->GetAnimInstance(); AnimInstance && AnimInstance->Montage_IsActive(Data.ActiveTurnMontage))
		{
			AnimInstance->Montage_Stop(0.15f, Data.ActiveTurnMontage);
		}
	}
	Data.ActiveTurnMontage = nullptr;
	if (Boss && Data.bRotationPolicySaved)
	{
		Boss->GetCharacterMovement()->bOrientRotationToMovement = Data.bPreviousOrientRotationToMovement;
		Boss->GetCharacterMovement()->bUseControllerDesiredRotation = Data.bPreviousUseControllerDesiredRotation;
		Boss->bUseControllerRotationYaw = Data.bPreviousUseControllerRotationYaw;
	}
	Data.bRotationPolicySaved = false;
}

EStateTreeRunStatus FBossAttackTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AbilityHandle = FGameplayAbilitySpecHandle();
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (!Boss || !IsValid(Data.AIController->TargetActor))
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.AIController->DecideNextAction(true);
	const EBossAction Action = Data.AIController->GetDesiredAction();
	if (Action != EBossAction::Attack && Action != EBossAction::Reposition)
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.AIController->StopMovement();
	if (!Boss->ActivatePattern(Data.AIController->PendingPattern, Data.AbilityHandle))
	{
		Data.AIController->ClearPendingPattern(Data.AIController->DecisionInterval);
		return EStateTreeRunStatus::Failed;
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBossAttackTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (!Boss || !IsValid(Data.AIController->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		return EStateTreeRunStatus::Failed;
	}
	const FGameplayAbilitySpec* Spec = Boss->GetAbilitySystemComponent()->FindAbilitySpecFromHandle(Data.AbilityHandle);
	if (Spec && Spec->IsActive())
	{
		return EStateTreeRunStatus::Running;
	}
	return Boss->WasLastPatternCancelled() ? EStateTreeRunStatus::Failed : EStateTreeRunStatus::Succeeded;
}

void FBossAttackTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr)
	{
		Boss->GetAbilitySystemComponent()->CancelAbilityHandle(Data.AbilityHandle);
		Data.AIController->ClearPendingPattern(Boss->WasLastPatternCancelled() ? Data.AIController->DecisionInterval : 0.0f);
	}
}
