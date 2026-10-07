#pragma once

#include "UObject/Interface.h"
#include "TerDamageable.generated.h"

struct FTerDamageContext;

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
	virtual bool ReceiveDamage(const FTerDamageContext& Context) = 0;
};
