#pragma once

#include "UObject/Interface.h"
#include "TerSummoningPawn.generated.h"

/** Marks a spawn target that summons other actors and can spawn without an AI controller. */
UINTERFACE(BlueprintType, Blueprintable)
class TERGAME_API UTerSummoningPawn : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API ITerSummoningPawn
{
	GENERATED_BODY()
};
