#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"

class AActor;
class UWorld;

/** Per-mode camera collision distance state, in centimeters from the sweep start. */
struct FTerCameraCollisionState
{
	/** Distance resolved last update. Negative until the first update. */
	float Distance = -1.0f;

	/** How far that distance was pulled in from the desired distance. */
	float PullDistance = 0.0f;
};

namespace TerCameraCollision
{
	/** Returns the unobstructed fraction of Start->End using the shared camera sphere-sweep policy. */
	TERGAME_API float SweepSegment(
		const UWorld* World,
		const FVector& Start,
		const FVector& End,
		float SweepRadius,
		TConstArrayView<const AActor*> IgnoredActors);

	/**
	 * Advances the state and returns the resolved distance. Pulling in is immediate; recovery eases only the
	 * pulled-in amount, so an unobstructed camera follows desired-distance changes exactly and a shrinking
	 * desired distance never moves the camera inside a distance that is still clear.
	 */
	TERGAME_API float ResolveDistance(
		FTerCameraCollisionState& State,
		float DesiredDistance,
		float UnobstructedDistance,
		float DeltaTime,
		float RecoveryInterpSpeed,
		bool bSnap);
}
