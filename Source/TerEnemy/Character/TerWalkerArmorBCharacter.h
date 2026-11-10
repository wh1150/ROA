#pragma once

#include "TerMeleeWalkerCharacter.h"
#include "TerWalkerArmorBCharacter.generated.h"

/** Common native base for sword and spear walkers wearing armor B. */
UCLASS()
class TERENEMY_API ATerWalkerArmorBCharacter : public ATerMeleeWalkerCharacter
{
	GENERATED_BODY()

public:
	ATerWalkerArmorBCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
};
