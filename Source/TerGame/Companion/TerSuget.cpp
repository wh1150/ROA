// Copyright Epic Games, Inc. All Rights Reserved.

#include "Companion/TerSuget.h"

#include "Companion/TerCompanionInterestSource.h"
#include "Companion/TerCompanionMovementComponent.h"
#include "Companion/TerCompanionPeekCoverComponent.h"
#include "Companion/TerCompanionTags.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "TimerManager.h"

namespace TerSugetRequestIds
{
	const FName Follow(TEXT("Suget.Follow"));
	const FName Investigate(TEXT("Suget.Investigate"));
	const FName ReturnToOwner(TEXT("Suget.ReturnToOwner"));
	const FName Frightened(TEXT("Suget.Frightened"));
	const FName Startled(TEXT("Suget.Startled"));
	const FName CatchUp(TEXT("Suget.CatchUp"));
}

ATerSuget::ATerSuget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PeekCoverFinder = CreateDefaultSubobject<UTerCompanionPeekCoverComponent>(TEXT("PeekCoverFinder"));

	auto AddBehaviorPolicy = [this](const FGameplayTag& BehaviorTag, float Priority, float MinimumActiveTime)
	{
		FTerCompanionBehaviorPolicy& Policy = BehaviorPolicies.AddDefaulted_GetRef();
		Policy.BehaviorTag = BehaviorTag;
		Policy.BasePriority = Priority;
		Policy.MinimumActiveTime = MinimumActiveTime;
		Policy.SwitchThreshold = 5.0f;
		Policy.bInterruptible = true;
	};
	AddBehaviorPolicy(TerCompanionTags::Behavior_Follow, 10.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_Investigate, 50.0f, 1.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_ReturnToOwner, 60.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_CatchUp, 70.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_Startled, 90.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_Frightened, 100.0f, 0.0f);

	IdleDialogueLines = {
		NSLOCTEXT("TerSuget", "IdleLine1", "어... 우리 어디 가는 거였지?"),
		NSLOCTEXT("TerSuget", "IdleLine2", "잠깐만... 너무 빠르잖아."),
		NSLOCTEXT("TerSuget", "IdleLine3", "이 근처엔 아무것도 없겠지...?"),
	};
}

void ATerSuget::BeginPlay()
{
	Super::BeginPlay();
	DefaultVisualRelativeRotation = GetVisualRoot()->GetRelativeRotation();

	FTerCompanionBehaviorRequest FollowRequest;
	FollowRequest.RequestId = TerSugetRequestIds::Follow;
	FollowRequest.BehaviorTag = TerCompanionTags::Behavior_Follow;
	SubmitBehaviorRequest(FollowRequest);

	const float DialogueDelay = FMath::FRandRange(IdleDialogueDelayRange.X, IdleDialogueDelayRange.Y);
	NextIdleDialogueAt = GetWorld()->GetTimeSeconds() + DialogueDelay;
}

void ATerSuget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateCurrentBehavior(DeltaSeconds);
	UpdateIdleDialogue();
}

void ATerSuget::NoticeInteractable(AActor* Interactable, FVector InterestLocation)
{
	if (!IsValid(Interactable) || bEncounterActive)
	{
		return;
	}

	InterestTarget = Interactable;
	CachedInterestLocation = InterestLocation;
	InterestOrbitAngle = FMath::FRandRange(0.0f, 360.0f);
	bDistractionTimerActive = false;
	GetWorldTimerManager().ClearTimer(DistractionTimerHandle);

	FTerCompanionBehaviorRequest InterestRequest;
	InterestRequest.RequestId = TerSugetRequestIds::Investigate;
	InterestRequest.BehaviorTag = TerCompanionTags::Behavior_Investigate;
	InterestRequest.TargetActor = Interactable;
	InterestRequest.TargetLocation = InterestLocation;
	InterestRequest.bUseTargetLocation = true;
	SubmitBehaviorRequest(InterestRequest);
}

void ATerSuget::NotifyEncounterStarted(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation)
{
	RegisterThreat(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
}

void ATerSuget::NotifyEncounterEnded()
{
	ActiveThreats.Reset();
	if (!bEncounterActive)
	{
		return;
	}

	GetWorldTimerManager().SetTimer(EncounterRecoveryTimerHandle, this, &ThisClass::FinishEncounterRecovery,
		EncounterRecoveryDelay, false);
}

void ATerSuget::RegisterThreat(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation)
{
	if (!IsValid(ThreatActor))
	{
		return;
	}

	ActiveThreats.Add(ThreatActor);
	BeginFrightenedResponse(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
}

void ATerSuget::UnregisterThreat(AActor* ThreatActor)
{
	ActiveThreats.Remove(ThreatActor);
	if (ActiveThreats.IsEmpty())
	{
		NotifyEncounterEnded();
		return;
	}

	if (CurrentThreat == ThreatActor)
	{
		AActor* ClosestThreat = nullptr;
		float ClosestDistanceSquared = BIG_NUMBER;
		for (AActor* ActiveThreat : ActiveThreats)
		{
			if (!IsValid(ActiveThreat))
			{
				continue;
			}

			const float DistanceSquared = FVector::DistSquared(GetActorLocation(), ActiveThreat->GetActorLocation());
			if (DistanceSquared < ClosestDistanceSquared)
			{
				ClosestDistanceSquared = DistanceSquared;
				ClosestThreat = ActiveThreat;
			}
		}

		if (ClosestThreat)
		{
			BeginFrightenedResponse(ClosestThreat, FVector::ZeroVector, false);
		}
	}
}

void ATerSuget::BeginFrightenedResponse(AActor* ThreatActor, const FVector& SuggestedHideLocation,
	bool bHasSuggestedHideLocation)
{
	const bool bStartingEncounter = !bEncounterActive;
	bEncounterActive = true;
	CurrentThreat = ThreatActor;
	GetWorldTimerManager().ClearTimer(EncounterRecoveryTimerHandle);

	if (PendingService != ETerCompanionService::None)
	{
		GetWorldTimerManager().ClearTimer(ServiceReactionTimerHandle);
		RemoveBehaviorRequest(TerSugetRequestIds::ReturnToOwner);
		OnServiceResponse.Broadcast(PendingService, ETerCompanionServiceResponse::BlockedByCombat);
		PendingService = ETerCompanionService::None;
	}

	if (bStartingEncounter || bHasSuggestedHideLocation)
	{
		SelectFrightenedDestination(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
	}
	else
	{
		// A new monster prompts validation, not an unconditional replacement of the current cover.
		NextCoverReevaluationAt = 0.0;
	}

	FTerCompanionBehaviorRequest FrightenedRequest;
	FrightenedRequest.RequestId = TerSugetRequestIds::Frightened;
	FrightenedRequest.BehaviorTag = TerCompanionTags::Behavior_Frightened;
	FrightenedRequest.TargetLocation = HideLocation;
	FrightenedRequest.bUseTargetLocation = true;
	SubmitBehaviorRequest(FrightenedRequest);
}

ETerCompanionServiceResponse ATerSuget::RequestService(ETerCompanionService Service)
{
	if (Service == ETerCompanionService::None || !IsValid(GetCompanionLeader()))
	{
		return ETerCompanionServiceResponse::Unavailable;
	}

	if (bEncounterActive)
	{
		OnServiceResponse.Broadcast(Service, ETerCompanionServiceResponse::BlockedByCombat);
		return ETerCompanionServiceResponse::BlockedByCombat;
	}

	if (FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <= FMath::Square(ServiceUseDistance))
	{
		OnServiceResponse.Broadcast(Service, ETerCompanionServiceResponse::AvailableNow);
		return ETerCompanionServiceResponse::AvailableNow;
	}

	PendingService = Service;
	GetWorldTimerManager().SetTimer(ServiceReactionTimerHandle, this, &ThisClass::BeginServiceReturn,
		ServiceReactionDelay, false);

	const ETerCompanionServiceResponse Response =
		GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate
		? ETerCompanionServiceResponse::Delayed
		: ETerCompanionServiceResponse::Returning;
	OnServiceResponse.Broadcast(Service, Response);
	return Response;
}

void ATerSuget::HandleActiveBehaviorChanged(const FTerCompanionBehaviorRequest& PreviousRequest,
	const FTerCompanionBehaviorRequest& NewRequest)
{
	Super::HandleActiveBehaviorChanged(PreviousRequest, NewRequest);

	if (NewRequest.BehaviorTag != TerCompanionTags::Behavior_Investigate)
	{
		bDistractionTimerActive = false;
		GetWorldTimerManager().ClearTimer(DistractionTimerHandle);
	}
}

void ATerSuget::HandleInterestSourceDetected(AActor* InterestActor, const FVector& InterestLocation)
{
	NoticeInteractable(InterestActor, InterestLocation);
}

void ATerSuget::UpdateCurrentBehavior(float DeltaSeconds)
{
	if (PeekCoverFinder)
	{
		PeekCoverFinder->SetDebugEnabled(bShowCoverDebug);
		PeekCoverFinder->SetPeekLeanAngle(SidePeekLeanAngle);
		PeekCoverFinder->SetArrivalTolerance(CoverArrivalRadius);
	}
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	AActor* Leader = GetCompanionLeader();
	if (!Movement || !IsValid(Leader))
	{
		return;
	}

	const FGameplayTag ActiveBehavior = GetActiveBehaviorTag();
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bShowCoverDebug && bEncounterActive && PeekCoverFinder)
	{
		DrawDebugSphere(GetWorld(), Leader->GetActorLocation(),
			PeekCoverFinder->SearchRadius, 32, FColor::Blue, false, 0.0f, 0, 2.0f);
	}
#endif
	if (ActiveBehavior == TerCompanionTags::Behavior_Frightened)
	{
		Movement->MaxSpeed = FrightenedSpeed;
		UpdateFrightenedCover();
		if (bUsingPeekCover && ActiveCover.MoveWaypoints.IsValidIndex(CoverWaypointIndex))
		{
			if (CoverWaypointIndex < ActiveCover.MoveWaypoints.Num() - 1 &&
				FVector::DistSquared(GetActorLocation(), ActiveCover.MoveWaypoints[CoverWaypointIndex]) <=
				FMath::Square(CoverArrivalRadius))
			{
				++CoverWaypointIndex;
			}
			Movement->SetPreciseMoveGoal(ActiveCover.MoveWaypoints[CoverWaypointIndex], CoverArrivalRadius);
		}
		else
		{
			Movement->SetMoveGoal(HideLocation);
		}
	}
	else if (ActiveBehavior == TerCompanionTags::Behavior_Investigate)
	{
		UpdateInvestigateBehavior(DeltaSeconds);
	}
	else if (ActiveBehavior == TerCompanionTags::Behavior_Startled)
	{
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
	}
	else if (ActiveBehavior == TerCompanionTags::Behavior_ReturnToOwner)
	{
		Movement->MaxSpeed = CatchUpSpeed;
		Movement->SetMoveGoal(GetFollowLocation());

		if (FVector::DistSquared(GetActorLocation(), Leader->GetActorLocation()) <= FMath::Square(ServiceUseDistance))
		{
			const ETerCompanionService CompletedService = PendingService;
			PendingService = ETerCompanionService::None;
			RemoveBehaviorRequest(TerSugetRequestIds::ReturnToOwner);
			if (CompletedService != ETerCompanionService::None)
			{
				OnServiceResponse.Broadcast(CompletedService, ETerCompanionServiceResponse::AvailableNow);
			}
		}
	}
	else
	{
		const float DistanceToLeader = FVector::Dist(GetActorLocation(), Leader->GetActorLocation());
		const bool bCatchingUp = ActiveBehavior == TerCompanionTags::Behavior_CatchUp || DistanceToLeader > CatchUpDistance;
		Movement->MaxSpeed = bCatchingUp ? CatchUpSpeed : FollowSpeed;
		Movement->SetMoveGoal(GetFollowLocation());

		if (ActiveBehavior == TerCompanionTags::Behavior_CatchUp && DistanceToLeader <= ResumeFollowDistance)
		{
			RemoveBehaviorRequest(TerSugetRequestIds::CatchUp);
		}
	}
	UpdateCoverPresentation(DeltaSeconds, ActiveBehavior == TerCompanionTags::Behavior_Frightened);
}

void ATerSuget::UpdateInvestigateBehavior(float DeltaSeconds)
{
	if (!IsValid(InterestTarget))
	{
		RemoveBehaviorRequest(TerSugetRequestIds::Investigate);
		return;
	}

	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	Movement->MaxSpeed = InvestigateSpeed;
	InterestOrbitAngle = FMath::Fmod(InterestOrbitAngle + InterestOrbitDegreesPerSecond * DeltaSeconds, 360.0f);

	const FVector InterestCenter = GetCurrentInterestLocation();
	const FVector OrbitOffset = FVector(InterestOrbitRadius, 0.0f, InterestHeight)
		.RotateAngleAxis(InterestOrbitAngle, FVector::UpVector);
	Movement->SetMoveGoal(InterestCenter + OrbitOffset);

	if (IsValid(GetCompanionLeader()) &&
		FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) > FMath::Square(InterestAbandonDistance))
	{
		StartDelayedInterestBreak();
	}
	else if (bDistractionTimerActive)
	{
		bDistractionTimerActive = false;
		GetWorldTimerManager().ClearTimer(DistractionTimerHandle);
	}
}

void ATerSuget::UpdateIdleDialogue()
{
	if (!GetWorld() || GetWorld()->GetTimeSeconds() < NextIdleDialogueAt)
	{
		return;
	}

	if (GetActiveBehaviorTag() == TerCompanionTags::Behavior_Follow && IdleDialogueLines.Num() > 0 &&
		IsValid(GetCompanionLeader()) &&
		FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <= FMath::Square(CatchUpDistance))
	{
		OnIdleDialogueRequested.Broadcast(IdleDialogueLines[FMath::RandRange(0, IdleDialogueLines.Num() - 1)]);
	}

	NextIdleDialogueAt = GetWorld()->GetTimeSeconds() +
		FMath::FRandRange(IdleDialogueDelayRange.X, IdleDialogueDelayRange.Y);
}

void ATerSuget::StartDelayedInterestBreak()
{
	if (bDistractionTimerActive)
	{
		return;
	}

	bDistractionTimerActive = true;
	const float Delay = FMath::FRandRange(DistractionDelayRange.X, DistractionDelayRange.Y);
	GetWorldTimerManager().SetTimer(DistractionTimerHandle, this, &ThisClass::RealizeLeaderIsGone, Delay, false);
}

void ATerSuget::RealizeLeaderIsGone()
{
	bDistractionTimerActive = false;
	if (bEncounterActive || GetActiveBehaviorTag() != TerCompanionTags::Behavior_Investigate ||
		!IsValid(GetCompanionLeader()) ||
		FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <= FMath::Square(InterestAbandonDistance))
	{
		return;
	}

	RemoveBehaviorRequest(TerSugetRequestIds::Investigate);

	FTerCompanionBehaviorRequest StartledRequest;
	StartledRequest.RequestId = TerSugetRequestIds::Startled;
	StartledRequest.BehaviorTag = TerCompanionTags::Behavior_Startled;
	SubmitBehaviorRequest(StartledRequest);
	OnStartled.Broadcast();
	GetWorldTimerManager().SetTimer(StartledTimerHandle, this, &ThisClass::FinishStartledReaction, StartledDuration, false);
}

void ATerSuget::FinishStartledReaction()
{
	RemoveBehaviorRequest(TerSugetRequestIds::Startled);

	FTerCompanionBehaviorRequest CatchUpRequest;
	CatchUpRequest.RequestId = TerSugetRequestIds::CatchUp;
	CatchUpRequest.BehaviorTag = TerCompanionTags::Behavior_CatchUp;
	SubmitBehaviorRequest(CatchUpRequest);
}

void ATerSuget::BeginServiceReturn()
{
	if (PendingService == ETerCompanionService::None)
	{
		return;
	}

	if (bEncounterActive)
	{
		OnServiceResponse.Broadcast(PendingService, ETerCompanionServiceResponse::BlockedByCombat);
		PendingService = ETerCompanionService::None;
		return;
	}

	FTerCompanionBehaviorRequest ReturnRequest;
	ReturnRequest.RequestId = TerSugetRequestIds::ReturnToOwner;
	ReturnRequest.BehaviorTag = TerCompanionTags::Behavior_ReturnToOwner;
	ReturnRequest.TargetActor = GetCompanionLeader();
	SubmitBehaviorRequest(ReturnRequest);
}

void ATerSuget::FinishEncounterRecovery()
{
	if (!ActiveThreats.IsEmpty())
	{
		return;
	}

	bEncounterActive = false;
	CurrentThreat = nullptr;
	bUsingPeekCover = false;
	CoverPeekSide = 0.0f;
	ActiveCover = FTerCompanionPeekCoverResult();
	CoverWaypointIndex = 0;
	CoverInvalidSince = -1.0;
	CoverValidationStatus = TEXT("NO COMBAT");
	RemoveBehaviorRequest(TerSugetRequestIds::Frightened);
}

void ATerSuget::SelectFrightenedDestination(AActor* ThreatActor, const FVector& SuggestedHideLocation,
	bool bHasSuggestedHideLocation)
{
	bUsingPeekCover = false;
	CoverPeekSide = 0.0f;
	ActiveCover = FTerCompanionPeekCoverResult();
	CoverWaypointIndex = 0;
	CoverInvalidSince = -1.0;
	NextCoverReevaluationAt = GetWorld() ? GetWorld()->GetTimeSeconds() + FMath::Max(0.05f, CoverReevaluationInterval) : 0.0;

	if (bHasSuggestedHideLocation)
	{
		HideLocation = SuggestedHideLocation;
		CoverValidationStatus = TEXT("EXPLICIT DESTINATION");
		return;
	}

	FTerCompanionPeekCoverResult CoverResult;
	if (PeekCoverFinder)
	{
		PeekCoverFinder->SetDebugEnabled(bShowCoverDebug);
		PeekCoverFinder->SetPeekLeanAngle(SidePeekLeanAngle);
		PeekCoverFinder->SetArrivalTolerance(CoverArrivalRadius);
	}
	if (PeekCoverFinder && PeekCoverFinder->FindBestPeekCover(GetCompanionLeader(), GetActiveThreatActors(), CoverResult))
	{
		ActiveCover = CoverResult;
		HideLocation = CoverResult.HideLocation;
		bUsingPeekCover = true;
		CoverValidationStatus = TEXT("MOVING TO COVER");
		CoverPeekSide = CoverResult.PeekDirection == ETerCompanionPeekDirection::Left ? -1.0f
			: CoverResult.PeekDirection == ETerCompanionPeekDirection::Right ? 1.0f : 0.0f;
		return;
	}

	const FVector ThreatLocation = IsValid(ThreatActor) ? ThreatActor->GetActorLocation() : GetActorLocation();
	FVector AwayDirection = GetActorLocation() - ThreatLocation;
	AwayDirection.Z = 0.0f;
	if (!AwayDirection.Normalize())
	{
		AwayDirection = -GetActorForwardVector();
		AwayDirection.Z = 0.0f;
		AwayDirection.Normalize();
	}

	const float CurrentThreatDistance = FVector::Dist2D(GetActorLocation(), ThreatLocation);
	const float MaximumFleeDistance = FMath::Max(FallbackFleeDistance, MaximumFallbackFleeDistance);
	const float TargetThreatDistance = FMath::Clamp(CurrentThreatDistance, FallbackFleeDistance,
		MaximumFleeDistance);
	HideLocation = ThreatLocation + AwayDirection * TargetThreatDistance;
	HideLocation.Z = GetActorLocation().Z;
	CoverValidationStatus = TEXT("NO COVER -> FLEE");
}

TArray<AActor*> ATerSuget::GetActiveThreatActors() const
{
	TArray<AActor*> Threats;
	for (AActor* Threat : ActiveThreats)
	{
		if (IsValid(Threat))
		{
			Threats.Add(Threat);
		}
	}
	return Threats;
}

void ATerSuget::UpdateFrightenedCover()
{
	if (!PeekCoverFinder || ActiveThreats.IsEmpty())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (bUsingPeekCover && (!IsValid(ActiveCover.CoverActor) || !IsValid(ActiveCover.CoverComponent)))
	{
		SelectFrightenedDestination(CurrentThreat, FVector::ZeroVector, false);
		return;
	}
	if (Now < NextCoverReevaluationAt)
	{
		return;
	}
	NextCoverReevaluationAt = Now + FMath::Max(0.05f, CoverReevaluationInterval);
	if (!bUsingPeekCover)
	{
		SelectFrightenedDestination(CurrentThreat, FVector::ZeroVector, false);
		return;
	}

	const bool bAtCover = CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 &&
		FVector::DistSquared(GetActorLocation(), HideLocation) <= FMath::Square(CoverArrivalRadius);
	bool bValid = PeekCoverFinder->IsCoverValid(ActiveCover, GetCompanionLeader(), GetActiveThreatActors(),
		bAtCover, CoverValidationStatus);
	if (bValid && !bAtCover && ActiveCover.MoveWaypoints.IsValidIndex(CoverWaypointIndex) &&
		!PeekCoverFinder->IsMoveSegmentClear(GetActorLocation(), ActiveCover.MoveWaypoints[CoverWaypointIndex]))
	{
		bValid = false;
		CoverValidationStatus = TEXT("MOVE ROUTE BLOCKED");
	}
	if (bValid)
	{
		CoverInvalidSince = -1.0;
		return;
	}
	if (CoverInvalidSince < 0.0)
	{
		CoverInvalidSince = Now;
	}
	if (Now - CoverInvalidSince >= CoverInvalidGracePeriod)
	{
		SelectFrightenedDestination(CurrentThreat, FVector::ZeroVector, false);
	}
}

void ATerSuget::UpdateCoverPresentation(float DeltaSeconds, bool bShouldPeek)
{
	USceneComponent* CompanionVisualRoot = GetVisualRoot();
	if (!CompanionVisualRoot)
	{
		return;
	}

	FRotator TargetRotation = DefaultVisualRelativeRotation;
	const UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	const bool bAtCover = bShouldPeek && bUsingPeekCover && CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 &&
		Movement && FVector::DistSquared(GetActorLocation(), HideLocation) <=
		FMath::Square(CoverArrivalRadius);
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bShowCoverDebug && bEncounterActive)
	{
		float CollisionRadius = 0.0f;
		float CollisionHalfHeight = 0.0f;
		GetSimpleCollisionCylinder(CollisionRadius, CollisionHalfHeight);
		DrawDebugSphere(GetWorld(), GetActorLocation(), CollisionRadius, 16, FColor::White, false, 0.0f);
		DrawDebugLine(GetWorld(), GetActorLocation(), HideLocation, FColor::Green, false, 0.0f);
		if (GEngine)
		{
			const FString Status = FString::Printf(
				TEXT("[Suget State] %s | %s | cover=%s waypoint=%d/%d atCover=%d | toHide=%.0f grace=%.1f/%.1f"),
				*GetActiveBehaviorTag().ToString(), *CoverValidationStatus, *GetNameSafe(ActiveCover.CoverActor),
				CoverWaypointIndex + 1, ActiveCover.MoveWaypoints.Num(), bAtCover,
				FVector::Dist(GetActorLocation(), HideLocation),
				CoverInvalidSince < 0.0 ? 0.0 : GetWorld()->GetTimeSeconds() - CoverInvalidSince, CoverInvalidGracePeriod);
			GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 0.1f, FColor::Yellow, Status, false);
		}
	}
	else if (GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(reinterpret_cast<uint64>(this));
	}
#endif
	if (bAtCover && IsValid(GetCompanionLeader()))
	{
		const float PlayerYaw = (GetCompanionLeader()->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
		TargetRotation.Yaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, PlayerYaw);
		TargetRotation.Roll -= CoverPeekSide * SidePeekLeanAngle;
	}

	const FQuat SmoothedRotation = FMath::QInterpTo(CompanionVisualRoot->GetRelativeRotation().Quaternion(),
		TargetRotation.Quaternion(), DeltaSeconds, PeekRotationInterpSpeed);
	CompanionVisualRoot->SetRelativeRotation(SmoothedRotation);
}

FVector ATerSuget::GetFollowLocation() const
{
	const AActor* Leader = GetCompanionLeader();
	return IsValid(Leader) ? Leader->GetActorTransform().TransformPositionNoScale(FollowOffset) : GetActorLocation();
}

FVector ATerSuget::GetCurrentInterestLocation() const
{
	if (IsValid(InterestTarget) &&
		InterestTarget->GetClass()->ImplementsInterface(UTerCompanionInterestSource::StaticClass()))
	{
		const FVector InterfaceLocation =
			ITerCompanionInterestSource::Execute_GetCompanionInterestLocation(InterestTarget, this);
		if (!InterfaceLocation.IsNearlyZero() || InterestTarget->GetActorLocation().IsNearlyZero())
		{
			return InterfaceLocation;
		}
	}

	return IsValid(InterestTarget) ? InterestTarget->GetActorLocation() : CachedInterestLocation;
}
