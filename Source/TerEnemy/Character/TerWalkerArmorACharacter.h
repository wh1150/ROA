#pragma once

#include "TerMeleeWalkerCharacter.h"
#include "TerWalkerArmorACharacter.generated.h"

/** Common native base for sword and spear walkers wearing armor A. */
UCLASS()
class TERENEMY_API ATerWalkerArmorACharacter : public ATerMeleeWalkerCharacter
{
	GENERATED_BODY()

public:
	ATerWalkerArmorACharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
};
