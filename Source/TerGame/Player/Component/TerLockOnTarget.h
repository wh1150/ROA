#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TerLockOnTarget.generated.h"

UINTERFACE(meta=(CannotImplementInterfaceInBlueprint))
class TERGAME_API UTerLockOnTarget : public UInterface
{
	GENERATED_BODY()
};

/**
 * Minimal capability required by the player lock-on system.
 * Player lock-on searches only APawn candidates; non-Pawn implementers cannot be acquired or switched to.
 */
class TERGAME_API ITerLockOnTarget
{
	GENERATED_BODY()

public:
	/** Returns false while this object must not be acquired or retained as a lock-on target. */
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const = 0;
};
