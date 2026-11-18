#pragma once

#include "CoreMinimal.h"

class ATerCharacter;
class AActor;

namespace TerInteractionPlacement
{
	/** Capsule-center transform. Callers own policy-specific ignored actor lists. */
	TERGAME_API bool IsStandingPlacementClear(const ATerCharacter* Interactor, const FTransform& Transform,
		FString* OutFailureReason = nullptr, TConstArrayView<AActor*> IgnoredActors = {});
}
