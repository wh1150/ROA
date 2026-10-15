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
