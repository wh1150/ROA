// Copyright Epic Games, Inc. All Rights Reserved.

#include "Suget/TerSugetEncounterEscapeComponent.h"

#include "Suget/TerSuget.h"
#include "Suget/TerCompanionMovementComponent.h"
#include "Engine/World.h"

void UTerSugetEncounterEscapeComponent::RegisterThreat(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation)
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	if (!IsValid(ThreatActor))
	{
		return;
	}

	if (!ActiveThreats.Contains(ThreatActor))
	{
		CancelSearch();
		NextCoverReevaluationAt = 0.0;
	}
	ActiveThreats.Add(ThreatActor);
	Suget.BeginFrightenedResponse(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
}

void UTerSugetEncounterEscapeComponent::UnregisterThreat(AActor* ThreatActor)
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	if (ActiveThreats.Remove(ThreatActor) > 0)
	{
		CancelSearch();
		NextCoverReevaluationAt = 0.0;
	}
	if (!HasThreats())
	{
		ScheduleEncounterRecovery();
		return;
	}

	if (Suget.CurrentThreat == ThreatActor)
	{
		AActor* ClosestThreat = FindClosestThreat(Suget.GetActorLocation());

		if (ClosestThreat)
		{
			Suget.BeginFrightenedResponse(ClosestThreat, FVector::ZeroVector, false);
		}
	}
}

void UTerSugetEncounterEscapeComponent::NotifyEncounterEnded()
{
	ActiveThreats.Reset();
	if (!bLeaderInCombat)
	{
		ScheduleEncounterRecovery();
	}
	else
	{
		ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
		Suget.CurrentThreat = FindClosestThreat(Suget.GetActorLocation());
		CancelSearch();
		RequestCoverReevaluation();
	}
}

void UTerSugetEncounterEscapeComponent::SetLeaderCombat(bool bInCombat)
{
	if (bLeaderInCombat == bInCombat)
	{
		return;
	}

	bLeaderInCombat = bInCombat;
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	if (bInCombat)
	{
		Suget.EncounterRecoveryReadyAt = -1.0;
		return;
	}

	LeaderOpponents.Reset();
	if (HasThreats())
	{
		Suget.CurrentThreat = FindClosestThreat(Suget.GetActorLocation());
		CancelSearch();
		RequestCoverReevaluation();
	}
	else
	{
		ScheduleEncounterRecovery();
	}
}

void UTerSugetEncounterEscapeComponent::UpdateLeaderOpponents(const TArray<TObjectPtr<AActor>>& Opponents)
{
	if (!bLeaderInCombat)
	{
		return;
	}

	TSet<TObjectPtr<AActor>> UpdatedOpponents;
	for (AActor* Opponent : Opponents)
	{
		if (IsValid(Opponent))
		{
			UpdatedOpponents.Add(Opponent);
		}
	}
	if (UpdatedOpponents.Num() == LeaderOpponents.Num() && LeaderOpponents.Includes(UpdatedOpponents))
	{
		return;
	}

	LeaderOpponents = MoveTemp(UpdatedOpponents);
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	CancelSearch();
	if (AActor* Threat = FindClosestThreat(Suget.GetActorLocation()))
	{
		if (Suget.HasPingDestination())
		{
			Suget.RecallToLeader();
		}
		Suget.BeginFrightenedResponse(Threat, FVector::ZeroVector, false);
	}
	else
	{
		// 플레이어의 전투 종료 유예 중에는 현재 엄폐 위치를 유지한다.
		Suget.CurrentThreat = nullptr;
	}
}

void UTerSugetEncounterEscapeComponent::ScheduleEncounterRecovery()
{
	CancelSearch();
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	if (Suget.bEncounterActive)
	{
		Suget.EncounterRecoveryReadyAt = GetWorld()->GetTimeSeconds() + FMath::Max(0.0f, Suget.EncounterRecoveryDelay);
	}
}


void UTerSugetEncounterEscapeComponent::UpdateFrightenedBehavior()
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	UTerCompanionMovementComponent* Movement = Suget.GetCompanionMovement();
	Movement->MaxSpeed = Suget.FrightenedSpeed;
	UpdateFrightenedCover();
	if (Suget.bUsingPeekCover && Suget.ActiveCover.MoveWaypoints.IsValidIndex(Suget.CoverWaypointIndex))
	{
		if (Suget.CoverWaypointIndex < Suget.ActiveCover.MoveWaypoints.Num() - 1 &&
			Movement->IsAtPreciseLocation(Suget.ActiveCover.MoveWaypoints[Suget.CoverWaypointIndex]))
		{
			++Suget.CoverWaypointIndex;
		}
		Movement->SetPreciseMoveGoal(Suget.ActiveCover.MoveWaypoints[Suget.CoverWaypointIndex], Suget.CoverArrivalRadius);
	}
	else
	{
		Movement->SetMoveGoal(Suget.HideLocation);
	}
}

void UTerSugetEncounterEscapeComponent::SelectFrightenedDestination(AActor* ThreatActor, const FVector& SuggestedHideLocation,
	bool bHasSuggestedHideLocation)
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	CancelSearch();
	bCoverRequestIsValidation = false;
	Suget.bUsingPeekCover = false;
	Suget.CoverPeekSide = 0.0f;
	Suget.ActiveCover = FTerCompanionPeekCoverResult();
	Suget.CoverWaypointIndex = 0;
	Suget.CoverInvalidSince = -1.0;
	NextCoverReevaluationAt = GetWorld() ? GetWorld()->GetTimeSeconds() + FMath::Max(0.05f, Suget.CoverReevaluationInterval) : 0.0;

	if (bHasSuggestedHideLocation)
	{
		Suget.HideLocation = SuggestedHideLocation;
		Suget.CoverValidationStatus = TEXT("EXPLICIT DESTINATION");
		return;
	}

	SetDebugEnabled(Suget.bShowCoverDebug);
	SetPeekLeanAngle(Suget.SidePeekLeanAngle);
	SetArrivalTolerance(Suget.CoverArrivalRadius);
	BeginSearch(Suget.GetCompanionLeader(), GetActiveThreatActors());

	const FVector ThreatLocation = IsValid(ThreatActor) ? ThreatActor->GetActorLocation() : Suget.GetActorLocation();
	FVector AwayDirection = Suget.GetActorLocation() - ThreatLocation;
	AwayDirection.Z = 0.0f;
	if (!AwayDirection.Normalize())
	{
		AwayDirection = -Suget.GetActorForwardVector();
		AwayDirection.Z = 0.0f;
		AwayDirection.Normalize();
	}

	const float CurrentThreatDistance = FVector::Dist2D(Suget.GetActorLocation(), ThreatLocation);
	const float MaximumFleeDistance = FMath::Max(Suget.FallbackFleeDistance, Suget.MaximumFallbackFleeDistance);
	const float TargetThreatDistance = FMath::Clamp(CurrentThreatDistance, Suget.FallbackFleeDistance,
		MaximumFleeDistance);
	Suget.HideLocation = ThreatLocation + AwayDirection * TargetThreatDistance;
	Suget.HideLocation.Z = Suget.GetActorLocation().Z;
	Suget.CoverValidationStatus = GetSearchStatus() == ETerCompanionCoverSearchStatus::Pending
		? TEXT("SEARCHING -> FLEE") : TEXT("NO COVER -> FLEE");
}

AActor* UTerSugetEncounterEscapeComponent::FindClosestThreat(const FVector& Location) const
{
	AActor* ClosestThreat = nullptr;
	float ClosestDistanceSquared = BIG_NUMBER;
	for (const TSet<TObjectPtr<AActor>>* Threats : {&ActiveThreats, &LeaderOpponents})
	{
		for (AActor* Threat : *Threats)
		{
			if (!IsValid(Threat))
			{
				continue;
			}

			const float DistanceSquared = FVector::DistSquared(Location, Threat->GetActorLocation());
			if (DistanceSquared < ClosestDistanceSquared)
			{
				ClosestThreat = Threat;
				ClosestDistanceSquared = DistanceSquared;
			}
		}
	}
	return ClosestThreat;
}

TArray<AActor*> UTerSugetEncounterEscapeComponent::GetActiveThreatActors() const
{
	TArray<AActor*> Threats;
	for (AActor* Threat : ActiveThreats)
	{
		if (IsValid(Threat))
		{
			Threats.Add(Threat);
		}
	}
	for (AActor* Threat : LeaderOpponents)
	{
		if (IsValid(Threat) && !ActiveThreats.Contains(Threat))
		{
			Threats.Add(Threat);
		}
	}
	return Threats;
}

void UTerSugetEncounterEscapeComponent::UpdateFrightenedCover()
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	if ((ActiveThreats.IsEmpty() && LeaderOpponents.IsEmpty()) || !IsValid(Suget.GetCompanionLeader()))
	{
		if (GetSearchStatus() != ETerCompanionCoverSearchStatus::Idle) CancelSearch();
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Suget.bUsingPeekCover && (!IsValid(Suget.ActiveCover.CoverActor) || !IsValid(Suget.ActiveCover.CoverComponent)))
	{
		SelectFrightenedDestination(Suget.CurrentThreat, FVector::ZeroVector, false);
		return;
	}
	ETerCompanionCoverSearchStatus Status = GetSearchStatus();
	if (Status == ETerCompanionCoverSearchStatus::Pending) Status = AdvanceSearch();
	if (Status == ETerCompanionCoverSearchStatus::Found || Status == ETerCompanionCoverSearchStatus::Failed)
	{
		FTerCompanionPeekCoverResult Result;
		const bool bValid = Status == ETerCompanionCoverSearchStatus::Found && GetSearchResult(Result);
		Suget.CoverValidationStatus = GetSearchReason();
		CancelSearch();
		NextCoverReevaluationAt = Now + FMath::Max(0.05f, Suget.CoverReevaluationInterval);
		if (bCoverRequestIsValidation)
		{
			if (bValid) Suget.CoverInvalidSince = -1.0;
			else
			{
				if (Suget.CoverInvalidSince < 0.0) Suget.CoverInvalidSince = Now;
				if (Now - Suget.CoverInvalidSince >= Suget.CoverInvalidGracePeriod)
					SelectFrightenedDestination(Suget.CurrentThreat, FVector::ZeroVector, false);
			}
		}
		else if (bValid)
		{
			Suget.ActiveCover = MoveTemp(Result);
			Suget.HideLocation = Suget.ActiveCover.HideLocation;
			Suget.bUsingPeekCover = true;
			Suget.CoverWaypointIndex = 0;
			Suget.CoverInvalidSince = -1.0;
			Suget.CoverValidationStatus = TEXT("MOVING TO COVER");
			Suget.CoverPeekSide = Suget.ActiveCover.PeekDirection == ETerCompanionPeekDirection::Left ? -1.0f
				: Suget.ActiveCover.PeekDirection == ETerCompanionPeekDirection::Right ? 1.0f : 0.0f;
		}
		else Suget.CoverValidationStatus = TEXT("NO COVER -> FLEE");
		return;
	}
	if (Status == ETerCompanionCoverSearchStatus::Pending || Now < NextCoverReevaluationAt) return;
	NextCoverReevaluationAt = Now + FMath::Max(0.05f, Suget.CoverReevaluationInterval);
	if (!Suget.bUsingPeekCover)
	{
		SelectFrightenedDestination(Suget.CurrentThreat, FVector::ZeroVector, false);
		return;
	}
	const UTerCompanionMovementComponent* Movement = Suget.GetCompanionMovement();
	const bool bAtCover = Suget.CoverWaypointIndex == Suget.ActiveCover.MoveWaypoints.Num() - 1
		&& Movement && Movement->IsAtPreciseLocation(Suget.HideLocation);
	const FVector* MoveTarget = !bAtCover && Suget.ActiveCover.MoveWaypoints.IsValidIndex(Suget.CoverWaypointIndex)
		? &Suget.ActiveCover.MoveWaypoints[Suget.CoverWaypointIndex] : nullptr;
	bCoverRequestIsValidation = true;
	BeginValidation(Suget.ActiveCover, Suget.GetCompanionLeader(), GetActiveThreatActors(), bAtCover, MoveTarget);
	Suget.CoverValidationStatus = TEXT("CHECKING COVER");
}

void UTerSugetEncounterEscapeComponent::ResetCoverValidation()
{
	bCoverRequestIsValidation = false;
	RequestCoverReevaluation();
}

void UTerSugetEncounterEscapeComponent::RequestCoverReevaluation()
{
	NextCoverReevaluationAt = 0.0;
}
