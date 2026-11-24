#pragma once

#include "UObject/Interface.h"
#include "TerSelfDrivenEnemy.generated.h"

/** Declares that an enemy class can run without an AI controller. */
UINTERFACE(meta=(CannotImplementInterfaceInBlueprint))
class TERGAME_API UTerSelfDrivenEnemy : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API ITerSelfDrivenEnemy
{
	GENERATED_BODY()
};
