// Copyright Epic Games, Inc. All Rights Reserved.

#include "Suget/TerSugetIdlePlayComponent.h"

#include "Animation/AnimSequence.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Player/TerPlayerController.h"
#include "Suget/Scan/TerScanComponent.h"
#include "Suget/TerCompanionMovementComponent.h"
#include "Suget/TerCompanionTags.h"
#include "Suget/TerSuget.h"
#include "Suget/TerSugetFaceComponent.h"

UTerSugetIdlePlayComponent::UTerSugetIdlePlayComponent()
	: IdlePlayAction(ETerSugetIdlePlay::None)
	, IdleBumpStage(EIdleBumpStage::HomeApproach)
{
	PrimaryComponentTick.bCanEverTick = false;
}

// --- 유휴 행동 요청 및 단계 실행 -----------------------------

void UTerSugetIdlePlayComponent::EnterIdleStage(ATerSuget& Suget, ETerSugetIdleStage Stage)
{
	if (IdlePlayAction == ETerSugetIdlePlay::None)
	{
		IdlePlayAction = ETerSugetIdlePlay::BodyBump;
		IdleBumpCount = 0;
		const FRotator Facing = Suget.GetLeaderFacingRotation();
		IdlePlayForward = Facing.Vector();
		IdleBumpSide = Facing.RotateVector(FVector::RightVector);
		if (auto* Face = Suget.FindComponentByClass<UTerSugetFaceComponent>())
			PreIdlePlayExpression = Face->PresetName;
	}
	if (Stage == ETerSugetIdleStage::ReturnHome) bIdleReturnRequested = false;
	SetIdleBumpStage(Suget, Stage);
}

void UTerSugetIdlePlayComponent::UpdateIdlePlayRequest(ATerSuget& Suget, FName RequestId)
{
	ATerPlayerController* LeaderController = Suget.RegisteredLeaderController.Get();
	AActor* Leader = Suget.GetCompanionLeader();
	const FGameplayTag Behavior = Suget.GetActiveBehaviorTag();
	const UTerCombatComponent* Combat = Leader ? Leader->FindComponentByClass<UTerCombatComponent>() : nullptr;
	const bool bPerforming = Behavior == TerCompanionTags::Behavior_IdlePlay && IdlePlayAction != ETerSugetIdlePlay::None;
	if (bPerforming && LeaderController && LeaderController->GetPlayerInactivitySeconds() < Suget.IdlePlayDelay &&
		IdleBumpStage != EIdleBumpStage::ReturnHome)
	{
		bIdleReturnRequested = true;
	}
	const bool bReturningHome = bPerforming && (IdleBumpStage == EIdleBumpStage::ReturnHome || bIdleReturnRequested);
	const bool bOwnBumpReaction = Behavior == TerCompanionTags::Behavior_IdlePlay &&
		IdlePlayAction == ETerSugetIdlePlay::BodyBump &&
		Combat && Combat->IsHarmlessStaggerActive();
	const bool bCanPlay = LeaderController && LeaderController->IsLocalController() && IsValid(Leader) &&
		!LeaderController->IsInventoryOpen() &&
		(bReturningHome || LeaderController->GetPlayerInactivitySeconds() >= Suget.IdlePlayDelay) &&
		Suget.GetWorld()->GetTimeSeconds() >= NextIdlePlayAt && !Suget.bEncounterActive && !Suget.bReturningViaLastSeenLocation &&
		Suget.GetWorld()->GetTimeSeconds() >= Suget.HitReactionUntil && (!Suget.ScanComponent || !Suget.ScanComponent->IsScanActive()) &&
		(Behavior == TerCompanionTags::Behavior_Follow || Behavior == TerCompanionTags::Behavior_IdlePlay) &&
		(!Combat || (!Combat->IsDead() && (!Combat->IsReacting() || bOwnBumpReaction))) &&
		(Behavior == TerCompanionTags::Behavior_IdlePlay ||
			FVector::DistSquared(Suget.GetActorLocation(), Leader->GetActorLocation()) <= FMath::Square(350.0f));
	if (!bCanPlay)
	{
		Suget.RemoveBehaviorRequest(RequestId);
		return;
	}
	FTerCompanionBehaviorRequest Request;
	Request.RequestId = RequestId;
	Request.BehaviorTag = TerCompanionTags::Behavior_IdlePlay;
	Request.TargetActor = Leader;
	Suget.SubmitBehaviorRequest(Request);
}

void UTerSugetIdlePlayComponent::StopIdlePlay(ATerSuget& Suget)
{
	bIdleReturnRequested = false;
	if (IdleBumpStage == EIdleBumpStage::GlanceTurn || IdleBumpStage == EIdleBumpStage::GlanceHold)
	{
		if (UTerSugetFaceComponent* Face = Suget.FindComponentByClass<UTerSugetFaceComponent>())
			Face->SetGaze(FTerSugetGazeRequest());
	}
	IdlePlayAction = ETerSugetIdlePlay::None;
	NextIdlePlayAt = Suget.GetWorld()->GetTimeSeconds() + Suget.IdlePlayDelay;
	Suget.GetCompanionMovement()->ClearMoveGoal();
	Suget.GetCompanionMovement()->StopMovementImmediately();
	Suget.bPresentationInitialized = false;
	if (!PreIdlePlayExpression.IsNone())
	{
		if (UTerSugetFaceComponent* Face = Suget.FindComponentByClass<UTerSugetFaceComponent>())
		{
			Face->SetExpressionByName(PreIdlePlayExpression, true, false);
		}
		PreIdlePlayExpression = NAME_None;
	}
}

bool UTerSugetIdlePlayComponent::UpdateIdlePlay(ATerSuget& Suget, float DeltaSeconds, FName RequestId)
{
	ACharacter* Leader = Cast<ACharacter>(Suget.GetCompanionLeader());
	UTerCompanionMovementComponent* Movement = Suget.GetCompanionMovement();
	if (!Leader)
	{
		Suget.RemoveBehaviorRequest(RequestId);
		return false;
	}
	const FVector Center = Leader->GetActorLocation();
	IdleBumpPauseElapsed += DeltaSeconds;
	if (IdleBumpStage == EIdleBumpStage::GlanceTurn || IdleBumpStage == EIdleBumpStage::GlanceHold)
	{
		if (UTerSugetFaceComponent* Face = Suget.FindComponentByClass<UTerSugetFaceComponent>())
		{
			const float TurnTime = IdleBumpStage == EIdleBumpStage::GlanceHold ? 1.0f
				: FMath::Clamp(IdleBumpPauseElapsed, 0.0f, 1.0f);
			const FVector LocalTarget = Suget.GetVisualRoot()->GetComponentTransform()
				.InverseTransformVectorNoScale(Center - Suget.GetVisualRoot()->GetComponentLocation());
			FTerSugetGazeRequest GazeRequest;
			GazeRequest.Mode = ETerSugetGazeMode::Direct;
			// Screen right on the robot's visor is the body's left.
			GazeRequest.Direction = FVector2D(-FMath::Sign(LocalTarget.Y), 0.0f);
			GazeRequest.Distance = 0.5f * TurnTime * TurnTime * (3.0f - 2.0f * TurnTime);
			Face->SetGaze(GazeRequest);
		}
	}
	Movement->MaxSpeed = 300.0f;
	const FVector FrontLeftDirection = (IdlePlayForward - IdleBumpSide).GetSafeNormal();
	const FVector FrontLeft = Center + FrontLeftDirection * Suget.IdlePlayRadius + FVector(0.0f, 0.0f, 25.0f);
	const FVector FrontRight = Center + (IdlePlayForward + IdleBumpSide).GetSafeNormal() * Suget.IdlePlayRadius + FVector(0.0f, 0.0f, 25.0f);
	switch (IdleBumpStage)
	{
	case EIdleBumpStage::HomeApproach:
		return MoveToIdleGoal(*Movement, Suget.GetFollowLocation());
	case EIdleBumpStage::InitialWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::LeftApproach:
		return MoveToIdleGoal(*Movement, FrontLeft);
	case EIdleBumpStage::LeftWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::TiltWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::RightApproach:
		return MoveToIdleGoal(*Movement, FrontRight);
	case EIdleBumpStage::RightWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::LeftReturn:
		return MoveToIdleGoal(*Movement, FrontLeft);
	case EIdleBumpStage::LeftReturnWatch:
	case EIdleBumpStage::AngryWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::DazedWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::Charge:
	{
		Movement->MaxSpeed = 500.0f;
		Movement->SetSoftMoveGoal(Center + FVector(0.0f, 0.0f, 25.0f), 20.0f);
		const float ContactDistance = Suget.GetCollisionComponent()->GetScaledSphereRadius() + Leader->GetCapsuleComponent()->GetScaledCapsuleRadius() + 5.0f;
		if (FVector::DistSquared2D(Suget.GetActorLocation(), Center) <= FMath::Square(ContactDistance) &&
			FMath::Abs(Suget.GetActorLocation().Z - Center.Z) <= Leader->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
		{
			++IdleBumpCount;
			if (UTerCombatComponent* Combat = Leader->FindComponentByClass<UTerCombatComponent>())
				Combat->PlayHarmlessStagger(Center - Suget.GetActorLocation(), 0.35f);
			return true;
		}
		break;
	}
	case EIdleBumpStage::Retreat:
		Movement->SetPreciseMoveGoal(FrontLeft, 2.0f);
		if (Movement->IsAtPreciseLocation(FrontLeft))
		{
			Movement->ClearMoveGoal();
			Movement->StopMovementImmediately();
			if (!Suget.IdleBumpAnimation || !Suget.SugetMesh->IsPlaying())
			{
				return true;
			}
		}
		break;
	case EIdleBumpStage::AfterDoubleWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::Bounce:
		return !Suget.IdleBumpBounceAnimation || !Suget.SugetMesh->IsPlaying();
	case EIdleBumpStage::Leave:
		return MoveToIdleGoal(*Movement, FrontLeft + FrontLeftDirection * 60.0f);
	case EIdleBumpStage::AwayWait:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::GlanceTurn:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::GlanceHold:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::ReturnFront:
		Movement->MaxSpeed = Suget.InterestRepositionSpeed;
		return MoveToIdleGoal(*Movement, FrontLeft);
	case EIdleBumpStage::FinalAngryWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::FinalDazedWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::SadWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::GroundApproach:
		return MoveToIdleGoal(*Movement, IdleGroundLocation);
	case EIdleBumpStage::GroundPlay:
	{
		// Keep rubbing the same patch until a non-camera input requests ReturnHome.
		const float Phase = IdleBumpPauseElapsed * 2.0f * PI / 1.6f;
		Movement->MaxSpeed = 40.0f;
		Movement->SetPreciseMoveGoal(IdleGroundLocation + IdleBumpSide * (FMath::Sin(Phase) * 8.0f), 2.0f);
		break;
	}
	case EIdleBumpStage::ReturnHome:
		Movement->MaxSpeed = Suget.CatchUpSpeed;
		Movement->SetPreciseMoveGoal(Suget.GetReturnLocation(), 2.0f);
		if (!Suget.bReturningViaLastSeenLocation && Movement->IsAtLocation(Suget.GetFollowLocation(), 12.0f))
		{
			StopIdlePlay(Suget);
			Suget.RemoveBehaviorRequest(RequestId);
			Suget.SetPresentationState(ETerSugetPresentationState::Idle);
			return true;
		}
		break;
	}
	return false;
}

bool UTerSugetIdlePlayComponent::MoveToIdleGoal(UTerCompanionMovementComponent& Movement, const FVector& Goal)
{
	Movement.SetPreciseMoveGoal(Goal, 2.0f);
	return Movement.IsAtPreciseLocation(Goal);
}

void UTerSugetIdlePlayComponent::SetIdleBumpStage(ATerSuget& Suget, EIdleBumpStage NewStage)
{
	const bool bWasGlancing = IdleBumpStage == EIdleBumpStage::GlanceTurn || IdleBumpStage == EIdleBumpStage::GlanceHold;
	if (bWasGlancing && NewStage != EIdleBumpStage::GlanceTurn && NewStage != EIdleBumpStage::GlanceHold)
	{
		if (UTerSugetFaceComponent* Face = Suget.FindComponentByClass<UTerSugetFaceComponent>())
			Face->SetGaze(FTerSugetGazeRequest());
	}
	IdleBumpStage = NewStage;
	IdleBumpPauseElapsed = 0.0f;
	Suget.GetCompanionMovement()->ClearMoveGoal();
	Suget.GetCompanionMovement()->StopMovementImmediately();
	if (NewStage == EIdleBumpStage::Retreat) return;
	FName Expression = Suget.IdleBumpRepeatExpression;
	switch (NewStage)
	{
	case EIdleBumpStage::HomeApproach:
	case EIdleBumpStage::InitialWatch:
	case EIdleBumpStage::LeftApproach:
	case EIdleBumpStage::LeftWatch:
	case EIdleBumpStage::ReturnHome:
		Expression = TEXT("Base");
		break;
	case EIdleBumpStage::TiltWatch:
	case EIdleBumpStage::RightApproach:
	case EIdleBumpStage::RightWatch:
	case EIdleBumpStage::LeftReturn:
	case EIdleBumpStage::LeftReturnWatch:
		Expression = TEXT("FlatEyes");
		break;
	case EIdleBumpStage::DazedWatch:
	case EIdleBumpStage::FinalDazedWatch:
		Expression = TEXT("Dazed");
		break;
	case EIdleBumpStage::SadWatch:
	case EIdleBumpStage::GroundApproach:
	case EIdleBumpStage::GroundPlay:
		Expression = TEXT("Sad_Small");
		break;
	case EIdleBumpStage::Charge:
		Expression = IdleBumpCount == 0 ? FName(TEXT("Dazed")) : Suget.IdleBumpRepeatExpression;
		break;
	default:
		break;
	}
	if (UTerSugetFaceComponent* Face = Suget.FindComponentByClass<UTerSugetFaceComponent>())
		Face->SetExpressionByName(Expression, true, false);
	UAnimSequence* Animation = nullptr;
	const bool bOneShot = NewStage == EIdleBumpStage::Charge || NewStage == EIdleBumpStage::Bounce;
	if (NewStage == EIdleBumpStage::Charge) Animation = Suget.IdleBumpAnimation;
	else if (NewStage == EIdleBumpStage::Bounce) Animation = Suget.IdleBumpBounceAnimation;
	else if (const FTerSugetPresentation* Idle = Suget.StatePresentations.Find(ETerSugetPresentationState::Idle)) Animation = Idle->Animation;
	if (Animation) Suget.SugetMesh->PlayAnimation(Animation, !bOneShot);
	if (NewStage == EIdleBumpStage::GroundApproach)
	{
		IdleGroundLocation = Suget.GetActorLocation();
		FHitResult GroundHit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SugetIdleGround), false, &Suget);
		QueryParams.AddIgnoredActor(Suget.GetCompanionLeader());
		if (Suget.GetWorld()->LineTraceSingleByChannel(GroundHit, IdleGroundLocation,
			IdleGroundLocation - FVector(0.0f, 0.0f, 500.0f), ECC_Visibility, QueryParams))
		{
			IdleGroundLocation = GroundHit.ImpactPoint + FVector(0.0f, 0.0f, Suget.GetCollisionComponent()->GetScaledSphereRadius() + 2.0f);
		}
	}
}

// --- 시선 연출 및 상태 조회 -----------------------------

void UTerSugetIdlePlayComponent::ApplyLookRotation(const ATerSuget& Suget, const FVector& LeaderLookLocation, FRotator& TargetRotation) const
{
	FVector LookLocation = LeaderLookLocation;
	const FVector AwayDirection = (IdlePlayForward - IdleBumpSide).GetSafeNormal();
	if (IdleBumpStage == EIdleBumpStage::Leave || IdleBumpStage == EIdleBumpStage::AwayWait)
		LookLocation = Suget.GetActorLocation() + AwayDirection * 200.0f;
	else if (IdleBumpStage == EIdleBumpStage::GlanceTurn || IdleBumpStage == EIdleBumpStage::GlanceHold)
	{
		// Turn partway over one second, then hold the same sidelong glare.
		const float TurnTime = IdleBumpStage == EIdleBumpStage::GlanceHold ? 1.0f
			: FMath::Clamp(IdleBumpPauseElapsed, 0.0f, 1.0f);
		const float TurnAlpha = TurnTime * TurnTime * (3.0f - 2.0f * TurnTime);
		LookLocation = Suget.GetActorLocation() + FRotator(0.0f, 110.0f * TurnAlpha, 0.0f).RotateVector(AwayDirection) * 200.0f;
		TargetRotation.Roll -= 20.0f * TurnAlpha;
	}
	else if (IdleBumpStage == EIdleBumpStage::GroundApproach || IdleBumpStage == EIdleBumpStage::GroundPlay)
	{
		LookLocation = Suget.GetActorLocation() + IdlePlayForward * 100.0f - FVector(0.0f, 0.0f, 60.0f);
		if (IdleBumpStage == EIdleBumpStage::GroundPlay)
			TargetRotation.Roll += FMath::Sin(IdleBumpPauseElapsed * 2.0f * PI / 1.6f) * 10.0f;
	}
	if (IdleBumpStage == EIdleBumpStage::TiltWatch) TargetRotation.Roll += 30.0f;
	const FRotator LocalLookRotation = Suget.GetActorTransform()
		.InverseTransformVectorNoScale(LookLocation - Suget.GetActorLocation()).Rotation();
	TargetRotation.Yaw += LocalLookRotation.Yaw;
	TargetRotation.Pitch += LocalLookRotation.Pitch;
}

bool UTerSugetIdlePlayComponent::UsesTimedRotation() const
{
	return IdleBumpStage == EIdleBumpStage::GlanceTurn || IdleBumpStage == EIdleBumpStage::GlanceHold ||
		IdleBumpStage == EIdleBumpStage::ReturnFront;
}

bool UTerSugetIdlePlayComponent::IsReturningHome() const
{
	return IdleBumpStage == EIdleBumpStage::ReturnHome;
}
