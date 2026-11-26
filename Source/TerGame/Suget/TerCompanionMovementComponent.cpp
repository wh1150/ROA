// Copyright Epic Games, Inc. All Rights Reserved.

#include "Suget/TerCompanionMovementComponent.h"
#include "Engine/World.h"

UTerCompanionMovementComponent::UTerCompanionMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UTerCompanionMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// 못움직임 방어처리 리셋
	if (ShouldSkipUpdate(DeltaTime) || !UpdatedComponent)
	{
		ResetBlockedMoveTime();
		return;
	}
	
	const double Now = GetWorld()->GetTimeSeconds();
	if (LastMovementSampleAt >= 0.0 && Now - LastMovementSampleAt > FMath::Max(0.1f, DeltaTime * 2.0f))
		ResetBlockedMoveTime();
	LastMovementSampleAt = Now;
	
	// 도착
	if (IsAtMoveGoal())
	{
		StopMovementImmediately();
		return;
	}

	// 이동해야함
	FVector DesiredVelocity = FVector::ZeroVector;
	FVector GoalDirection = FVector::ZeroVector;
	float RemainingDistance = 0.0f;
	float GoalSpeed = MaxSpeed;
	bool bNormalBraking = false;
	bool bPreciseBraking = false;
	
	// 목표 지점이 있을 경우
	if (bHasMoveGoal)
	{
		// 목표 위치
		const FVector ToGoal = MoveGoal - UpdatedComponent->GetComponentLocation();
		
		// 도착 위치 - 러프 > 디테일
		const float GoalRadius = PreciseFinalApproachDistance >= 0.0f || bSoftMoveGoal ? 0.0f : ArrivalRadius;
		
		
		// 도착 여부 체크
		if (ToGoal.SizeSquared() > FMath::Square(GoalRadius))
		{
			RemainingDistance = FMath::Max(0.0f, ToGoal.Size() - GoalRadius);
			GoalDirection = ToGoal.GetSafeNormal();
			
			// 러프 도착위치 체크			
			if (PreciseFinalApproachDistance >= 0.0f)
			{
				// 디테일 도착 위치 체크
				if (RemainingDistance <= PreciseFinalApproachDistance)
				{
					// Finish exactly without teleporting through an obstacle. A blocked sweep is not arrival.
					FHitResult FinalHit;
					SafeMoveUpdatedComponent(ToGoal, UpdatedComponent->GetComponentQuat(), true, FinalHit);
					StopMovementImmediately();
					return;
				}
				
				bPreciseBraking = RemainingDistance <= FMath::Max(BrakingDistance, PreciseFinalApproachDistance);
				GoalSpeed = FMath::Min(GoalSpeed, FMath::Sqrt(2.0f * FMath::Max(Deceleration, 1.0f) * RemainingDistance));
				GoalSpeed = FMath::Min(GoalSpeed, ToGoal.Size() / FMath::Max(DeltaTime, SMALL_NUMBER));
			}
			else if (bSoftMoveGoal)
			{
				// Gentle returns keep their current momentum instead of instantly projecting it toward the goal.
				bNormalBraking = SoftAccelerationLimit < 0.0f;
				GoalSpeed *= FMath::Clamp(RemainingDistance / SoftBrakingDistance, 0.0f, 1.0f);
				GoalSpeed = FMath::Min(GoalSpeed, FMath::Sqrt(2.0f * FMath::Max(Deceleration, 1.0f) * RemainingDistance));
			}
			else
			{
				const float BrakeRange = FMath::Max(BrakingDistance, 1.0f);
				bNormalBraking = !bBurstMoveGoal && RemainingDistance <= BrakeRange;
				if (bNormalBraking)
				{
					GoalSpeed *= FMath::Sqrt(RemainingDistance / BrakeRange);
				}
			}
			DesiredVelocity = GoalDirection * GoalSpeed;
		}
		else
		{
			StopMovementImmediately();
			return;
		}
	}

	
	const bool bSlowingDown = DesiredVelocity.SizeSquared() < Velocity.SizeSquared();
	const float ChangeRate = bSoftMoveGoal && SoftAccelerationLimit >= 0.0f ? SoftAccelerationLimit
		: (DesiredVelocity.IsNearlyZero() || bSlowingDown ? Deceleration : Acceleration);
	Velocity = bBurstMoveGoal ? DesiredVelocity
		: FMath::VInterpConstantTo(Velocity, DesiredVelocity, DeltaTime, ChangeRate);
	if (bNormalBraking || bPreciseBraking)
	{
		// Remove lateral momentum near arrival and enforce the chosen braking profile even for short ranges.
		Velocity = GoalDirection * FMath::Min(Velocity.Size(), GoalSpeed);
	}
	if (bHasMoveGoal)
	{
		// Never travel farther than the remaining gap in a single frame, regardless of braking strength.
		Velocity = Velocity.GetClampedToMaxSize(RemainingDistance / FMath::Max(DeltaTime, SMALL_NUMBER));
	}

	if (Velocity.IsNearlyZero())
	{
		Velocity = FVector::ZeroVector;
		ResetBlockedMoveTime();
		return;
	}

	const FVector BeforeMove = UpdatedComponent->GetComponentLocation();
	const FVector CommandedMove = Velocity * DeltaTime;
	FHitResult Hit;
	SafeMoveUpdatedComponent(Velocity * DeltaTime, UpdatedComponent->GetComponentQuat(), true, Hit);
	// A head-on slide makes a near-zero move that overwrites Hit with a non-blocking result.
	const bool bBlocked = Hit.IsValidBlockingHit();
	if (bBlocked)
	{
		SlideAlongSurface(Velocity * DeltaTime, 1.0f - Hit.Time, Hit.Normal, Hit);
	}
	// Velocity can remain high while a sweep is blocked; measure the achieved displacement instead.
	const float AchievedProgress = FVector::DotProduct(UpdatedComponent->GetComponentLocation() - BeforeMove,
		CommandedMove.GetSafeNormal());
	if (bHasMoveGoal && bBlocked && CommandedMove.Size() > DeltaTime * 5.0f &&
		AchievedProgress < CommandedMove.Size() * 0.75f)
		BlockedMoveSeconds += DeltaTime;
	else
		ResetBlockedMoveTime();
	if (IsAtMoveGoal())
	{
		StopMovementImmediately();
	}
}

void UTerCompanionMovementComponent::StopMovementImmediately()
{
	Super::StopMovementImmediately();
	Velocity = FVector::ZeroVector;
	ResetBlockedMoveTime();
}

void UTerCompanionMovementComponent::SetMoveGoal(const FVector& NewMoveGoal)
{
	bBurstMoveGoal = false;
	bSoftMoveGoal = false;
	PreciseFinalApproachDistance = -1.0f;
	MoveGoal = NewMoveGoal;
	bHasMoveGoal = true;
}

void UTerCompanionMovementComponent::SetSoftMoveGoal(const FVector& NewMoveGoal, float SlowdownDistance,
	float AccelerationLimit)
{
	SetMoveGoal(NewMoveGoal);
	bSoftMoveGoal = true;
	SoftBrakingDistance = FMath::Max(1.0f, SlowdownDistance);
	SoftAccelerationLimit = AccelerationLimit < 0.0f ? -1.0f : FMath::Max(1.0f, AccelerationLimit);
}

void UTerCompanionMovementComponent::SetBurstMoveGoal(const FVector& NewMoveGoal)
{
	SetMoveGoal(NewMoveGoal);
	bBurstMoveGoal = true;
}

void UTerCompanionMovementComponent::SetPreciseMoveGoal(const FVector& NewMoveGoal, float FinalApproachDistance)
{
	bBurstMoveGoal = false;
	bSoftMoveGoal = false;
	MoveGoal = NewMoveGoal;
	PreciseFinalApproachDistance = FMath::Max(0.01f, FinalApproachDistance);
	bHasMoveGoal = true;
}

void UTerCompanionMovementComponent::ClearMoveGoal()
{
	bBurstMoveGoal = false;
	bSoftMoveGoal = false;
	PreciseFinalApproachDistance = -1.0f;
	bHasMoveGoal = false;
	ResetBlockedMoveTime();
}

bool UTerCompanionMovementComponent::IsAtMoveGoal() const
{
	return bHasMoveGoal && (PreciseFinalApproachDistance >= 0.0f
		? IsAtPreciseLocation(MoveGoal) : IsAtLocation(MoveGoal, bSoftMoveGoal ? 0.0f : ArrivalRadius));
}

bool UTerCompanionMovementComponent::IsAtPreciseLocation(const FVector& Location) const
{
	constexpr float PrecisionTolerance = 0.001f;
	return UpdatedComponent && FVector::DistSquared(UpdatedComponent->GetComponentLocation(), Location) <=
		FMath::Square(PrecisionTolerance);
}

bool UTerCompanionMovementComponent::IsAtLocation(const FVector& Location, float AcceptanceRadius) const
{
	// One millimetre absorbs float rounding and near-zero velocity without changing the braking boundary.
	constexpr float ArrivalEpsilon = 0.1f;
	return UpdatedComponent && FVector::DistSquared(UpdatedComponent->GetComponentLocation(), Location) <=
		FMath::Square(FMath::Max(0.0f, AcceptanceRadius) + ArrivalEpsilon);
}
