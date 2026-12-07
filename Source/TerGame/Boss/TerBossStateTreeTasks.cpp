#include "Boss/TerBossStateTreeTasks.h"

#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "AbilitySystemComponent.h"
#include "StateTreeExecutionContext.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Animation/AnimSequenceBase.h"

namespace BossStateTreeTasksPrivate
{
	// 회전 애니메이션의 남은 회전각 커브(-각도 → 0). 발이 딛는 타이밍에 맞춰 줄어들어 이 비율로 돌면 발이 미끄러지지 않는다.
	const FName TurnRemainingCurveName(TEXT("DistanceCurve"));

	// 몽타주 위치의 커브 값을 시작 값과 비교해 회전 진행도(0~1)를 구한다. 커브가 없으면 시간 기반 이즈 인/아웃을 쓴다.
	// 위치는 Task 경과 시간으로 계산한다. Montage_GetPosition은 자동 블렌드 아웃이 시작되면 0을 돌려줘 회전이 처음으로 튄다.
	float GetTurnProgress(const UAnimMontage* Montage, float TimeAlpha)
	{
		const float Fallback = FMath::InterpEaseInOut(0.0f, 1.0f, TimeAlpha, 2.0f);
		if (TimeAlpha >= 1.0f) { return 1.0f; }
		if (!Montage || Montage->SlotAnimTracks.IsEmpty()) { return Fallback; }
		const float MontagePosition = TimeAlpha * Montage->GetPlayLength();
		const FAnimSegment* Segment = Montage->SlotAnimTracks[0].AnimTrack.GetSegmentAtTime(MontagePosition);
		float PositionInAnim = 0.0f;
		const UAnimSequenceBase* Sequence = Segment ? Segment->GetAnimationData(MontagePosition, PositionInAnim) : nullptr;
		if (!Sequence) { return Fallback; }
		const float Start = Sequence->EvaluateCurveData(TurnRemainingCurveName, FAnimExtractContext(0.0));
		if (FMath::IsNearlyZero(Start)) { return Fallback; }
		const float Remaining = Sequence->EvaluateCurveData(TurnRemainingCurveName, FAnimExtractContext(static_cast<double>(PositionInAnim)));
		return FMath::Clamp(1.0f - Remaining / Start, 0.0f, 1.0f);
	}
}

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

	// 허용각 밖이면 각도에 맞는 발 돌리기 동작을 한 번 재생한다. 몽타주가 없으면 기존 속도 회전으로 보정한다.
	Data.TurnStartYaw = Boss->GetActorRotation().Yaw;
	Data.TurnYawDelta = FMath::FindDeltaAngleDegrees(Data.TurnStartYaw,
		(Data.AIController->TargetActor->GetActorLocation() - Boss->GetActorLocation()).Rotation().Yaw);
	const bool bTurnLeft = Data.TurnYawDelta < 0.0f;
	const bool bTurn180 = FMath::Abs(Data.TurnYawDelta) >= 90.0f;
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
		// 동작은 유지하되 회전 목표는 현재 타겟 방향을 따라가 끝나는 순간 타겟을 바라본다.
		// 목표 각도는 직전 값에서 이어 붙여 타겟이 등 뒤를 지나가도 회전 방향이 뒤집히지 않게 한다.
		Data.TurnElapsed += DeltaTime;
		const float TargetYaw = (Data.AIController->TargetActor->GetActorLocation() - Boss->GetActorLocation()).Rotation().Yaw;
		Data.TurnYawDelta += FMath::FindDeltaAngleDegrees(Data.TurnStartYaw + Data.TurnYawDelta, TargetYaw);
		const float Alpha = BossStateTreeTasksPrivate::GetTurnProgress(Data.ActiveTurnMontage, FMath::Clamp(Data.TurnElapsed / Data.TurnDuration, 0.0f, 1.0f));
		FRotator Rotation = Boss->GetActorRotation();
		Rotation.Yaw = Data.TurnStartYaw + Data.TurnYawDelta * Alpha;
		Boss->SetActorRotation(Rotation);
		// 몽타주가 블렌드 아웃 중이어도 재생 시간 끝까지 돌고, 끝나면 블렌드 아웃을 기다리지 않고 다음 판단으로 넘어간다.
		return Data.TurnElapsed < Data.TurnDuration ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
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
		// 같은 예약으로는 다시 돌지 않는다. 타겟이 계속 돌아도 공격 선딜 추적으로 넘어간다.
		Data.AIController->MarkPendingTurnDone();
	}
	Data.bRotationPolicySaved = false;
}

EStateTreeRunStatus FBossObserveTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	Data.Elapsed = 0.0f;
	Data.bRotationPolicySaved = false;
	Data.ActiveObserveMontage = nullptr;
	if (!Boss || !IsValid(Data.AIController->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.AIController->StopMovement();
	// 이동 방향으로 몸을 돌리면 옆걸음이 앞걸음이 되므로 회전은 이 Task가 직접 맡는다.
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	Data.bPreviousOrientRotationToMovement = Movement->bOrientRotationToMovement;
	Data.bPreviousUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
	Data.bPreviousUseControllerRotationYaw = Boss->bUseControllerRotationYaw;
	Data.bRotationPolicySaved = true;
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Boss->bUseControllerRotationYaw = false;

	const TArray<TObjectPtr<UAnimMontage>>& Montages = Data.AIController->ObserveMontages;
	UAnimMontage* Montage = Montages.Num() > 0 ? Montages[FMath::RandRange(0, Montages.Num() - 1)].Get() : nullptr;
	if (UAnimInstance* AnimInstance = Boss->GetMesh()->GetAnimInstance(); AnimInstance && Montage && AnimInstance->Montage_Play(Montage) > 0.0f)
	{
		// 루프 애니메이션이므로 같은 섹션으로 이어 붙여 Observe가 끝날 때까지 반복한다.
		const FName Section = Montage->GetSectionName(0);
		AnimInstance->Montage_SetNextSection(Section, Section, Montage);
		Data.ActiveObserveMontage = Montage;
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBossObserveTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (!Boss || !IsValid(Data.AIController->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Elapsed += DeltaTime;
	// 루트모션 이동은 Actor 방향 기준이라, 타겟을 계속 바라보면 옆걸음이 타겟 주위를 도는 원이 된다.
	// StateTree 밖에서 시작된 패턴(스토커 발악 등)이 재생 중이면 몸 방향은 그 패턴이 맡는다(user 2026-12-03: 박힌 채 회전).
	if (!Boss->IsPatternActive() && Data.AIController->ShouldTurnBodyToTarget())
	{
		FRotator Rotation = Boss->GetActorRotation();
		Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw,
			(Data.AIController->TargetActor->GetActorLocation() - Boss->GetActorLocation()).Rotation().Yaw,
			Data.AIController->ObserveTurnSpeed * DeltaTime);
		Boss->SetActorRotation(Rotation);
	}
	// 판단은 Controller Tick이 계속 갱신한다. 할 행동이 생기면 Evaluate로 돌아간다.
	return Data.Elapsed >= Data.MinDuration && Data.AIController->GetDesiredAction() != EBossAction::Inactive
		? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FBossObserveTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (Boss && Data.ActiveObserveMontage)
	{
		if (UAnimInstance* AnimInstance = Boss->GetMesh()->GetAnimInstance(); AnimInstance && AnimInstance->Montage_IsActive(Data.ActiveObserveMontage))
		{
			AnimInstance->Montage_Stop(0.25f, Data.ActiveObserveMontage);
		}
	}
	Data.ActiveObserveMontage = nullptr;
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
