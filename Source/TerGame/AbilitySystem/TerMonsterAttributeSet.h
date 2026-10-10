#pragma once

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "TerMonsterAttributeSet.generated.h"

/** Combat attributes for monsters, whose outgoing damage stays in pattern data. */
UCLASS()
class TERGAME_API UTerMonsterAttributeSet : public UTerCharacterAttributeSet
{
	GENERATED_BODY()

public:
	UTerMonsterAttributeSet();
};
