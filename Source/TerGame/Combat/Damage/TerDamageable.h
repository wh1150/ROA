#pragma once

#include "Combat/Damage/TerDamageTypes.h"
#include "UObject/Interface.h"
#include "TerDamageable.generated.h"

UINTERFACE()
class TERGAME_API UTerDamageable : public UInterface
{
	GENERATED_BODY()
};

/** Synchronous entry point for targets that can resolve combat damage. */
class TERGAME_API ITerDamageable
{
	GENERATED_BODY()

public:
	/** Returns true when the request was valid and resolved, even if defense reduced its damage to zero. */
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) = 0;
};
