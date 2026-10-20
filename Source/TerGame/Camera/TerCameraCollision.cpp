#include "Camera/TerCameraCollision.h"

#include "CollisionQueryParams.h"
#include "Engine/World.h"

float TerCameraCollision::SweepSegment(
	const UWorld* World,
	const FVector& Start,
	const FVector& End,
	const float SweepRadius,
	const TConstArrayView<const AActor*> IgnoredActors)
{
	if (!World || SweepRadius <= 0.0f || Start.Equals(End))
	{
		return 1.0f;
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerCameraCollision), false);
	for (const AActor* IgnoredActor : IgnoredActors)
	{
		if (IgnoredActor)
		{
			QueryParams.AddIgnoredActor(IgnoredActor);
		}
	}

	FHitResult Hit;
	const bool bHit = World->SweepSingleByChannel(
		Hit,
		Start,
		End,
		FQuat::Identity,
		ECC_Camera,
		FCollisionShape::MakeSphere(SweepRadius),
		QueryParams);
	return bHit ? FMath::Clamp(Hit.Time, 0.0f, 1.0f) : 1.0f;
}

float TerCameraCollision::ResolveDistance(
	FTerCameraCollisionState& State,
	float DesiredDistance,
	float UnobstructedDistance,
	const float DeltaTime,
	const float RecoveryInterpSpeed,
	const bool bSnap)
{
	DesiredDistance = FMath::Max(0.0f, DesiredDistance);
	UnobstructedDistance = FMath::Clamp(UnobstructedDistance, 0.0f, DesiredDistance);
	const float TargetPullDistance = DesiredDistance - UnobstructedDistance;

	float Distance = UnobstructedDistance;
	if (!bSnap && State.Distance >= 0.0f && TargetPullDistance < State.PullDistance)
	{
		const float PullDistance = (RecoveryInterpSpeed > 0.0f)
			? FMath::FInterpTo(State.PullDistance, TargetPullDistance, DeltaTime, RecoveryInterpSpeed)
			: TargetPullDistance;
		Distance = FMath::Max(DesiredDistance - PullDistance, FMath::Min(State.Distance, UnobstructedDistance));
	}

	State.Distance = Distance;
	State.PullDistance = DesiredDistance - Distance;
	return Distance;
}
