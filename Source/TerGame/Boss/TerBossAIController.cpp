#include "Boss/TerBossAIController.h"
#include "Boss/Ability/TerBossAttackAbility.h"
#include "AbilitySystemComponent.h"

#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossPatternSelectorComponent.h"
#include "Boss/Data/TerBossBalanceData.h"
#include "Components/StateTreeAIComponent.h"
#include "Combat/Message/TerEnemyPlayerDetectedMessage.h"
#include "Combat/Message/TerEnemyPlayerLostMessage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

ABossAIController::ABossAIController()
{
	PrimaryActorTick.bCanEverTick = true;
	StateTreeComponent = CreateDefaultSubobject<UStateTreeAIComponent>(TEXT("StateTreeComponent"));
	StateTreeComponent->SetStartLogicAutomatically(false);
	StateTreeComponent->AddTickPrerequisiteActor(this);
	BrainComponent = StateTreeComponent;
	bStartAILogicOnPossess = false;
}

void ABossAIController::StartCombat(AActor* InTarget)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	if (!HasAuthority() || !Boss || Boss->IsDead() || !IsValid(InTarget) || InTarget == Boss)
	{
		return;
	}
	// 전투 시작 전에는 StateTree를 실행하지 않는다. 타겟은 아레나에서 명시적으로 전달한다.
	if (const FBossBalanceTableRow* Balance = Boss->GetBalanceValues())
	{
		const FBossBalanceTableRow& Values = *Balance;
		ApproachDistance = Values.ApproachDistance;
		AttackTurnSpeed = Values.AttackTurnSpeed;
		AttackFacingTolerance = Values.AttackFacingTolerance;
		RepositionDistance = Values.RepositionDistance;
		RepositionAngle = Values.RepositionAngle;
		TurnToTargetSpeed = Values.TurnToTargetSpeed;
	}
	EndCombat();
	TargetActor = InTarget;
	bCombatActive = true;
	if (bFocusTargetDuringCombat) { SetFocus(InTarget, EAIFocusPriority::Gameplay); }
	Boss->OnCombatStateChanged(true);
	Boss->NotifyEncounterStarted(InTarget);
	DecideNextAction(true);
	StateTreeComponent->StartLogic();
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerEnemyPlayerDetectedMessage Message;
		Message.DiscovererCharacter = Boss;
		Message.TargetPlayer = InTarget;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCombatGameplayTags::Event_PlayerDetected, Message);
	}
}

void ABossAIController::EndCombat()
{
	const bool bWasCombatActive = bCombatActive;
	AActor* PreviousTargetActor = IsValid(TargetActor) ? TargetActor.Get() : nullptr;
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());

	bCombatActive = false;
	if (Boss)
	{
		Boss->OnCombatStateChanged(false);
	}
	StateTreeComponent->StopLogic(TEXT("Boss combat ended"));
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	bIdleTurning = false;
	TargetActor = nullptr;
	DistanceToTarget = 0.0f;
	AngleToTarget = 0.0f;
	NextDecisionAt = RetryDecisionAt = 0.0;
	RearTargetSince = -1.0;
	ClearPendingPattern();
	DesiredAction = GetDesiredAction();

	if (bWasCombatActive && PreviousTargetActor && UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerEnemyPlayerLostMessage Message;
		Message.Instigator = Boss;
		Message.TargetPlayer = PreviousTargetActor;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCombatGameplayTags::Event_PlayerLost, Message);
	}
}

void ABossAIController::OnUnPossess()
{
	EndCombat();
	Super::OnUnPossess();
}

void ABossAIController::UpdateCombatContext()
{
	const APawn* Boss = GetPawn();
	if (!Boss || !IsValid(TargetActor))
	{
		DistanceToTarget = AngleToTarget = 0.0f;
		RearTargetSince = -1.0;
		return;
	}
	const FVector Offset = TargetActor->GetActorLocation() - Boss->GetActorLocation();
	DistanceToTarget = Offset.Size2D();
	AngleToTarget = FMath::FindDeltaAngleDegrees(Boss->GetActorRotation().Yaw, Offset.Rotation().Yaw);
	if (DistanceToTarget <= RepositionDistance && FMath::Abs(AngleToTarget) >= RepositionAngle)
	{
		if (RearTargetSince < 0.0) { RearTargetSince = GetWorld()->GetTimeSeconds(); }
	}
	else { RearTargetSince = -1.0; }
}

bool ABossAIController::ShouldTurnBodyToTarget()
{
	if (IdleTurnStartAngle <= 0.0f) { return true; }
	const float Angle = FMath::Abs(AngleToTarget);
	if (Angle >= IdleTurnStartAngle) { bIdleTurning = true; }
	else if (Angle <= IdleTurnStopAngle) { bIdleTurning = false; }
	return bIdleTurning;
}

void ABossAIController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	Super::UpdateControlRotation(DeltaTime, bUpdatePawn);
	// 서 있을 때 시작 각도 안이면 포커스가 몸을 돌리지 않게 컨트롤 회전을 몸 방향에 맞춘다.
	const APawn* Boss = GetPawn();
	if (bCombatActive && Boss && Boss->GetVelocity().SizeSquared2D() < FMath::Square(10.0f) && !ShouldTurnBodyToTarget())
	{
		SetControlRotation(Boss->GetActorRotation());
	}
}

void ABossAIController::Tick(float DeltaSeconds)
{
	// StateTree 컴포넌트가 현재 거리/각도를 읽기 전에 갱신한다.
	if (HasAuthority()) { DecideNextAction(); }
	else { UpdateCombatContext(); }
	Super::Tick(DeltaSeconds);
	if (bCombatActive && (!IsValid(TargetActor) || !GetPawn()))
	{
		EndCombat();
		return;
	}
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	if (Boss && IsValid(TargetActor) && !Boss->IsDead() && !Boss->IsStaggered() && Boss->IsTrackingAttackTarget())
	{
		const FVector ToTarget = TargetActor->GetActorLocation() - Boss->GetActorLocation();
		Boss->TrackAttackTarget(ToTarget.Rotation().Yaw, ToTarget.Size2D(), AttackTurnSpeed, DeltaSeconds);
	}
	if (HasAuthority() && Boss && Boss->IsPatternActive())
	{
		for (const FGameplayAbilitySpec& Spec : Boss->GetAbilitySystemComponent()->GetActivatableAbilities())
		{
			if (Spec.IsActive())
			{
				if (UBossAttackAbility* Attack = Cast<UBossAttackAbility>(Spec.GetPrimaryInstance()))
				{
					Attack->UpdateWindupApproach(DeltaSeconds);
					Attack->UpdateChaseWarp(DeltaSeconds);
					Attack->UpdateMovementSafety(DeltaSeconds);
				}
			}
		}
	}
}

EBossAction ABossAIController::GetDesiredAction() const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	if (!Boss || Boss->IsDead())
	{
		return EBossAction::Dead;
	}
	if (Boss->IsStaggered())
	{
		return EBossAction::Stagger;
	}
	return IsValid(TargetActor) ? DesiredAction : EBossAction::Inactive;
}

void ABossAIController::TurnTowardsTarget(float DeltaSeconds)
{
	APawn* Boss = GetPawn();
	DecideNextAction();
	if (!Boss || !IsValid(TargetActor) || GetDesiredAction() != EBossAction::TurnToTarget)
	{
		return;
	}
	FRotator Rotation = Boss->GetActorRotation();
	Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw,
		(TargetActor->GetActorLocation() - Boss->GetActorLocation()).Rotation().Yaw, TurnToTargetSpeed * DeltaSeconds);
	Boss->SetActorRotation(Rotation);
	// 회전 완료만 즉시 반영한다. 공간 계획은 판단 주기와 공격 진입 시 다시 검증한다.
	UpdateCombatContext();
	if (FMath::Abs(AngleToTarget) <= GetPendingFacingTolerance())
	{
		DesiredAction = EBossAction::Attack;
		DecisionReason = TEXT("Reserved pattern ready");
	}
}

void ABossAIController::ClearPendingPattern(float RetryDelay)
{
	PendingPattern = nullptr;
	PendingMovementPlan = FBossMovementPlan();
	PendingSince = 0.0;
	bPendingTurnDone = false;
	DesiredAction = EBossAction::Inactive;
	RetryDecisionAt = GetWorld() ? GetWorld()->GetTimeSeconds() + RetryDelay : 0.0;
	NextDecisionAt = 0.0;
}

float ABossAIController::GetPendingFacingTolerance() const
{
	// 준비 이동은 도약 중 타겟을 향해 돌기 때문에 별도로 좁히지 않는다.
	return PendingPattern && PendingPattern->StartFacingTolerance >= 0.0f
		? PendingPattern->StartFacingTolerance : AttackFacingTolerance;
}

float ABossAIController::GetBackOffDistance() const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	if (!Boss || !IsValid(TargetActor)) { return 0.0f; }
	float Nearest = 0.0f;
	for (const UBossPatternData* Pattern : Boss->PatternSelector->Patterns)
	{
		if (!Pattern || Pattern->Purpose != EBossPatternPurpose::Attack) { continue; }
		// 지금 거리에서 쓸 수 있는 패턴(준비 이동/선딜 접근 포함)이 하나라도 있으면 물러나지 않는다.
		if (Boss->PatternSelector->IsPatternAvailable(Pattern, DistanceToTarget, false)) { return 0.0f; }
		const float MinDistance = Pattern->bUseHardRange ? Pattern->HardMinDistance
			: FMath::Max(0.0f, Pattern->IdealMinDistance - Pattern->DistanceFalloff);
		if (DistanceToTarget < MinDistance && Boss->PatternSelector->IsPatternAvailable(Pattern, MinDistance + 1.0f, false))
		{
			Nearest = Nearest > 0.0f ? FMath::Min(Nearest, MinDistance) : MinDistance;
		}
	}
	return Nearest > 0.0f ? Nearest + BackOffMargin : 0.0f;
}

float ABossAIController::GetSpacingDistance(float Margin) const
{
	if (!PendingPattern)
	{
		if (const float BackOff = GetBackOffDistance(); BackOff > 0.0f) { return BackOff; }
		float ReadyDistance = 0.0f;
		if (const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn()))
		{
			for (const UBossPatternData* Pattern : Boss->PatternSelector->Patterns)
			{
				if (!Pattern || Pattern->Purpose != EBossPatternPurpose::Attack) { continue; }
				const float Distance = Pattern->bUseHardRange
					? FMath::Clamp(Pattern->IdealMaxDistance, Pattern->HardMinDistance, Pattern->HardMaxDistance) : Pattern->IdealMaxDistance;
				if (Distance > 0.0f && Boss->PatternSelector->IsPatternAvailable(Pattern, Distance, false))
				{
					ReadyDistance = ReadyDistance > 0.0f ? FMath::Min(ReadyDistance, Distance) : Distance;
				}
			}
		}
		// 공통 접근 거리가 실제 공격 거리보다 커도 그 밖에서 멈춰 기다리지 않는다.
		return FMath::Max(0.0f, (ReadyDistance > 0.0f ? FMath::Min(ApproachDistance, ReadyDistance) : ApproachDistance) - Margin);
	}
	const float Min = PendingPattern->bUseHardRange ? PendingPattern->HardMinDistance : 0.0f;
	const float Max = PendingPattern->bUseHardRange ? PendingPattern->HardMaxDistance : PendingPattern->IdealMaxDistance + PendingPattern->DistanceFalloff;
	const float Lower = FMath::Min(Min + Margin, (Min + Max) * 0.5f);
	const float Upper = FMath::Max(Max - Margin, (Min + Max) * 0.5f);
	return FMath::Clamp((PendingPattern->IdealMinDistance + PendingPattern->IdealMaxDistance) * 0.5f, Lower, Upper);
}

void ABossAIController::DecideNextAction(bool bForce)
{
	UpdateCombatContext();
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetPawn());
	if (!Boss || Boss->IsDead() || Boss->IsStaggered() || !IsValid(TargetActor))
	{
		ClearPendingPattern();
		DesiredAction = GetDesiredAction();
		DecisionReason = TEXT("Combat unavailable");
		return;
	}
	// 선딜/타격/후딜 동안은 거리 변화로 다른 행동을 선택하지 않는다.
	if (Boss->IsPatternActive()) { return; }
	if (!Boss->GetCharacterMovement()->IsMovingOnGround())
	{
		ClearPendingPattern(DecisionInterval);
		DecisionReason = TEXT("Waiting for landing before next pattern");
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < RetryDecisionAt || (!bForce && Now < NextDecisionAt)) { return; }
	NextDecisionAt = Now + DecisionInterval;
	if (PendingPattern && (Now - PendingSince > PreparationTimeout
		|| !Boss->PatternSelector->IsPatternAvailable(PendingPattern, DistanceToTarget)))
	{
		ClearPendingPattern(DecisionInterval);
		DecisionReason = TEXT("Preparation expired or pattern unavailable");
		return;
	}
	// 후방 패턴은 타겟이 계속 뒤에 있을 때만 유지한다. 앞으로 돌아오면 일반 패턴을 다시 고른다.
	if (PendingPattern && PendingPattern->Purpose == EBossPatternPurpose::Reposition && RearTargetSince < 0.0)
	{
		ClearPendingPattern();
		DecisionReason = TEXT("Target left the rear: reposition cancelled");
		return;
	}
	if (!PendingPattern)
	{
		if (RearTargetSince >= 0.0 && Now - RearTargetSince >= RearTargetHoldTime)
		{
			PendingPattern = Boss->PatternSelector->SelectPattern(DistanceToTarget, EBossPatternPurpose::Reposition);
		}
		if (!PendingPattern && CanSelectPattern()) { PendingPattern = Boss->PatternSelector->SelectPattern(DistanceToTarget); }
		PendingSince = Now;
		bPendingTurnDone = false;
	}
	if (!PendingPattern)
	{
		// 준비된 패턴이 모두 더 먼 거리용이면 간격 이동(Spacing)으로 그 거리까지 물러난다.
		const bool bBackOff = GetBackOffDistance() > 0.0f;
		DesiredAction = bBackOff || DistanceToTarget > GetSpacingDistance(0.0f) ? EBossAction::Approach : EBossAction::Inactive;
		DecisionReason = bBackOff ? TEXT("Too close for every ready pattern: backing off")
			: DesiredAction == EBossAction::Approach ? TEXT("Closing combat distance") : TEXT("No ready pattern: waiting");
		return;
	}
	const UBossAttackAbility* PendingAttack = Cast<UBossAttackAbility>(PendingPattern->AbilityClass->GetDefaultObject());
	FString SpatialFailure;
	if (PendingAttack && !PendingAttack->BuildMovementPlan(Boss, TargetActor, PendingPattern, PendingMovementPlan, SpatialFailure))
	{
		ClearPendingPattern(DecisionInterval);
		DecisionReason = SpatialFailure;
		return;
	}
	if (PendingPattern->Purpose == EBossPatternPurpose::Reposition)
	{
		DesiredAction = EBossAction::Reposition;
		DecisionReason = TEXT("Rear target held: reposition reserved");
	}
	else if (!(PendingAttack && PendingAttack->CanPrepareAtDistance(DistanceToTarget))
		&& !(PendingAttack && PendingAttack->CanWindupApproachAtDistance(PendingPattern, DistanceToTarget))
		&& DistanceToTarget > (PendingPattern->bUseHardRange
		? FMath::Clamp(PendingPattern->IdealMaxDistance, PendingPattern->HardMinDistance, PendingPattern->HardMaxDistance)
		: PendingPattern->IdealMaxDistance) + 40.0f)
	{
		DesiredAction = EBossAction::Approach;
		DecisionReason = TEXT("Preparing reserved pattern distance");
	}
	// 허용각 밖이면 회전 몽타주로 한 번 돈다. 그 뒤 남은 오차는 선딜 추적/준비 도약 중 회전이 맡는다.
	// 시작 전 정렬이 필수인 PreAlign 공격만 다시 정렬한다.
	else if ((!bPendingTurnDone || (PendingAttack && PendingAttack->RequiresAttackPreAlignment()))
		&& FMath::Abs(AngleToTarget) > GetPendingFacingTolerance())
	{
		DesiredAction = EBossAction::TurnToTarget;
		DecisionReason = TEXT("Aligning reserved pattern");
	}
	else
	{
		DesiredAction = EBossAction::Attack;
		DecisionReason = TEXT("Reserved pattern ready");
	}
}
