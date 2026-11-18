#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"

class ATerCharacter;
class AActor;

namespace TerInteractionPlacement
{
	/** Local approach Z is ignored. Callers choose the trace height and collision exclusions. */
	TERGAME_API bool ProjectApproachFloor(const AActor* Target, const FTransform& LocalTransform,
		float ReferenceHeight, float TraceAbove, float TraceBelow, ECollisionChannel Channel,
		const AActor* Interactor, FTransform& OutFloor, TConstArrayView<AActor*> IgnoredActors = {});

	/** Capsule-center transform. Callers own policy-specific ignored actor lists. */
	TERGAME_API bool IsStandingPlacementClear(const ATerCharacter* Interactor, const FTransform& Transform,
		FString* OutFailureReason = nullptr, TConstArrayView<AActor*> IgnoredActors = {});
}
