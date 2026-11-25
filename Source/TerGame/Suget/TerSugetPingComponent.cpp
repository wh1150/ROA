// Copyright Epic Games, Inc. All Rights Reserved.

#include "Suget/TerSugetPingComponent.h"

#include "Suget/TerSuget.h"
#include "Suget/TerCompanionMovementComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"

void UTerSugetPingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearDestination();
	PingRouteSearch = FPingRouteSearch();
	PingWaypoints.Empty();
	Super::EndPlay(EndPlayReason);
}

bool UTerSugetPingComponent::MoveToPing(FVector Location, FVector SurfaceNormal, bool bSurfaceDestination)
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	if (!GetWorld() || !IsValid(Suget.GetCompanionLeader()) || Location.ContainsNaN() || SurfaceNormal.ContainsNaN() ||
		(bSurfaceDestination && SurfaceNormal.IsNearlyZero())) return false;
	const float Radius = Suget.GetCollisionComponent()->GetScaledSphereRadius();
	FVector Goal = bSurfaceDestination
		? Location + SurfaceNormal.GetSafeNormal() * FMath::Max(80.0f, Radius + 10.0f) : Location;
	// Surface pings use the separate 50m aim trace; only air pings are constrained to 30m.
	const FVector LeaderLocation = Suget.GetCompanionLeader()->GetActorLocation();
	const FVector Offset = Goal - LeaderLocation;
	if (!bSurfaceDestination && Offset.SizeSquared() > FMath::Square(ATerSuget::PingMaximumRange))
	{
		Goal = LeaderLocation + Offset.GetSafeNormal() * ATerSuget::PingMaximumRange;
		Location = Goal;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SugetPingDestination), false, &Suget);
	Params.AddIgnoredActor(Suget.GetCompanionLeader());
	if (GetWorld()->OverlapBlockingTestByProfile(Goal, FQuat::Identity, Suget.GetCollisionComponent()->GetCollisionProfileName(),
		FCollisionShape::MakeSphere(Radius), Params)) return false;
	// 직행이 막히면 충돌 지점을 우회 탐색의 첫 단서로 사용한다.
	FHitResult DirectHit;
	const bool bDirect = IsPingSegmentClear(Suget.GetActorLocation(), Goal, DirectHit);
	CancelPingRouteSearch();
	Suget.PrepareForPing();
	bHasPingDestination = true;
	PingLocation = Location;
	PingMoveGoal = Goal;
	PingWaypoints.Reset();
	PingWaypointIndex = 0;
	if (bDirect)
	{
		PingWaypoints.Add(Goal);
		PingRouteStatus = ETerSugetPingRouteStatus::Ready;
	}
	else
	{
		BeginPingRouteSearch(Goal, &DirectHit);
		Suget.GetCompanionMovement()->ClearMoveGoal();
		Suget.GetCompanionMovement()->StopMovementImmediately();
	}
	NextPingRouteCheckAt = GetWorld()->GetTimeSeconds() + 0.25;
	Suget.GetCompanionMovement()->ResetBlockedMoveTime();
	return true;
}

bool UTerSugetPingComponent::ClearDestination()
{
	const bool bWasActive = bHasPingDestination;
	CancelPingRouteSearch();
	PingRouteStatus = ETerSugetPingRouteStatus::None;
	bHasPingDestination = false;
	PingWaypoints.Reset();
	return bWasActive;
}

bool UTerSugetPingComponent::IsPingSegmentClear(const FVector& Start, const FVector& End, FHitResult& Hit) const
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SugetPingRoute), false, &Suget);
	Params.AddIgnoredActor(Suget.GetCompanionLeader());
	return !GetWorld()->SweepSingleByProfile(Hit, Start, End, FQuat::Identity,
		Suget.GetCollisionComponent()->GetCollisionProfileName(),
		FCollisionShape::MakeSphere(Suget.GetCollisionComponent()->GetScaledSphereRadius()), Params);
}

void UTerSugetPingComponent::UpdatePingMovement(float DeltaSeconds, float MoveSpeed)
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	UTerCompanionMovementComponent* Movement = Suget.GetCompanionMovement();
	Movement->MaxSpeed = MoveSpeed;
	if (PingWaypoints.IsValidIndex(PingWaypointIndex) &&
		Movement->IsAtPreciseLocation(PingWaypoints[PingWaypointIndex])) ++PingWaypointIndex;
	const double Now = GetWorld()->GetTimeSeconds();
	// 경로 재검사와 우회 탐색, 지름길 검사가 이번 프레임의 예산을 공유한다.
	FPingRouteBudget Budget;
	Budget.Deadline = FPlatformTime::Seconds() + 0.00075;
	if (DeltaSeconds > 0.0f && !Movement->IsAtPreciseLocation(PingMoveGoal))
	{
		if (Now >= NextPingRouteCheckAt && Budget.Queries > 0 && Budget.HasWork())
		{
			if (PingWaypoints.IsValidIndex(PingWaypointIndex))
			{
				// Current-segment safety takes priority over shortcuts and background planning.
				FHitResult Hit;
				--Budget.Queries;
				--Budget.Operations;
				const bool bClear = IsPingSegmentClear(Suget.GetActorLocation(), PingWaypoints[PingWaypointIndex], Hit);
				if (!bClear || Movement->GetBlockedMoveSeconds() >= 0.5f)
				{
					if (!PingRouteSearch.IsActive()) BeginPingRouteSearch(PingMoveGoal);
					if (!bClear)
					{
						PingWaypoints.Reset();
						PingWaypointIndex = 0;
						PingShortcutIndex = INDEX_NONE;
						Movement->ClearMoveGoal();
						Movement->StopMovementImmediately();
					}
				}
				else if (PingShortcutIndex <= PingWaypointIndex) PingShortcutIndex = PingWaypoints.Num() - 1;
			}
			else if (!PingRouteSearch.IsActive()) BeginPingRouteSearch(PingMoveGoal);
			NextPingRouteCheckAt = Now + (PingWaypoints.IsValidIndex(PingWaypointIndex) ? 0.25 : 1.0);
		}
		if (PingRouteSearch.IsActive()) AdvancePingRouteSearch(Budget);
		if (PingRouteSearch.Phase == EPingRoutePhase::Done)
		{
			Swap(PingWaypoints, PingRouteSearch.BestRoute);
			PingWaypointIndex = 0;
			CancelPingRouteSearch();
			PingRouteStatus = ETerSugetPingRouteStatus::Ready;
			NextPingRouteCheckAt = Now + 0.25;
			Movement->ResetBlockedMoveTime();
		}
		else if (PingRouteSearch.Phase == EPingRoutePhase::Failed)
		{
			CancelPingRouteSearch();
			PingRouteStatus = PingWaypoints.IsValidIndex(PingWaypointIndex)
				? ETerSugetPingRouteStatus::Ready : ETerSugetPingRouteStatus::Failed;
			NextPingRouteCheckAt = Now + (PingWaypoints.IsValidIndex(PingWaypointIndex) ? 0.25 : 1.0);
		}
		while (PingShortcutIndex > PingWaypointIndex && Budget.Queries > 0 && Budget.HasWork())
		{
			FHitResult Hit;
			--Budget.Queries;
			--Budget.Operations;
			if (IsPingSegmentClear(Suget.GetActorLocation(), PingWaypoints[PingShortcutIndex], Hit))
			{
				PingWaypointIndex = PingShortcutIndex;
				PingShortcutIndex = INDEX_NONE;
			}
			else --PingShortcutIndex;
		}
	}
	if (PingWaypoints.IsValidIndex(PingWaypointIndex))
		Movement->SetPreciseMoveGoal(PingWaypoints[PingWaypointIndex], 5.0f);
	else
	{
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
	}
	const FVector Direction = PingWaypoints.IsValidIndex(PingWaypointIndex)
		? PingWaypoints[PingWaypointIndex] - Suget.GetActorLocation() : FVector::ZeroVector;
	if (!Direction.IsNearlyZero(1.0f))
	{
		const FRotator Rotation(0.0f, Direction.Rotation().Yaw, 0.0f);
		Suget.SetActorRotation(FMath::RInterpTo(Suget.GetActorRotation(), Rotation, DeltaSeconds, 6.0f));
	}
	if (Movement->IsAtPreciseLocation(PingMoveGoal))
	{
		CancelPingRouteSearch();
		PingRouteStatus = ETerSugetPingRouteStatus::Ready;
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
	}
}
