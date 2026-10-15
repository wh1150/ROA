#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"

class AActor;
class UWorld;

namespace TerCameraCollision
{
	/** Returns the unobstructed fraction of Start->End using the shared camera sphere-sweep policy. */
	TERGAME_API float SweepSegment(
		const UWorld* World,
		const FVector& Start,
		const FVector& End,
		float SweepRadius,
		TConstArrayView<const AActor*> IgnoredActors);
}
