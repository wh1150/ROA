// Copyright Epic Games, Inc. All Rights Reserved.

#include "Companion/TerCompanionMovementComponent.h"

UTerCompanionMovementComponent::UTerCompanionMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UTerCompanionMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (ShouldSkipUpdate(DeltaTime) || !UpdatedComponent)
	{
		return;
	}

	FVector DesiredVelocity = FVector::ZeroVector;
	if (bHasMoveGoal)
	{
		const FVector ToGoal = MoveGoal - UpdatedComponent->GetComponentLocation();
		const float GoalRadius = PreciseArrivalRadius >= 0.0f ? PreciseArrivalRadius : ArrivalRadius;
		if (ToGoal.SizeSquared() > FMath::Square(GoalRadius))
		{
			float GoalSpeed = MaxSpeed;
			if (PreciseArrivalRadius >= 0.0f)
			{
				const float RemainingDistance = FMath::Max(0.0f, ToGoal.Size() - GoalRadius);
				GoalSpeed = FMath::Min(GoalSpeed, FMath::Sqrt(2.0f * FMath::Max(Deceleration, 1.0f) * RemainingDistance));
				GoalSpeed = FMath::Min(GoalSpeed, ToGoal.Size() / FMath::Max(DeltaTime, SMALL_NUMBER));
			}
			DesiredVelocity = ToGoal.GetSafeNormal() * GoalSpeed;
		}
		else if (PreciseArrivalRadius >= 0.0f)
		{
			StopMovementImmediately();
			return;
		}
	}

	const bool bPreciseBraking = PreciseArrivalRadius >= 0.0f && DesiredVelocity.SizeSquared() < Velocity.SizeSquared();
	const float ChangeRate = DesiredVelocity.IsNearlyZero() || bPreciseBraking ? Deceleration : Acceleration;
	Velocity = FMath::VInterpConstantTo(Velocity, DesiredVelocity, DeltaTime, ChangeRate);
	if (bHasMoveGoal && PreciseArrivalRadius >= 0.0f)
	{
		const float Distance = FVector::Dist(MoveGoal, UpdatedComponent->GetComponentLocation());
		Velocity = Velocity.GetClampedToMaxSize(Distance / FMath::Max(DeltaTime, SMALL_NUMBER));
	}

	if (Velocity.IsNearlyZero())
	{
		Velocity = FVector::ZeroVector;
		return;
	}

	FHitResult Hit;
	SafeMoveUpdatedComponent(Velocity * DeltaTime, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Hit.IsValidBlockingHit())
	{
		SlideAlongSurface(Velocity * DeltaTime, 1.0f - Hit.Time, Hit.Normal, Hit);
	}
}

void UTerCompanionMovementComponent::StopMovementImmediately()
{
	Super::StopMovementImmediately();
	Velocity = FVector::ZeroVector;
}

void UTerCompanionMovementComponent::SetMoveGoal(const FVector& NewMoveGoal)
{
	PreciseArrivalRadius = -1.0f;
	MoveGoal = NewMoveGoal;
	bHasMoveGoal = true;
}

void UTerCompanionMovementComponent::SetPreciseMoveGoal(const FVector& NewMoveGoal, float AcceptanceRadius)
{
	MoveGoal = NewMoveGoal;
	PreciseArrivalRadius = FMath::Max(1.0f, AcceptanceRadius);
	bHasMoveGoal = true;
}

void UTerCompanionMovementComponent::ClearMoveGoal()
{
	PreciseArrivalRadius = -1.0f;
	bHasMoveGoal = false;
}

bool UTerCompanionMovementComponent::IsAtMoveGoal() const
{
	return bHasMoveGoal && UpdatedComponent &&
		FVector::DistSquared(UpdatedComponent->GetComponentLocation(), MoveGoal) <=
		FMath::Square(PreciseArrivalRadius >= 0.0f ? PreciseArrivalRadius : ArrivalRadius);
}
