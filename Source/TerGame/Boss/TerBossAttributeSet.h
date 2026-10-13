#pragma once

#include "AbilitySystem/TerMonsterAttributeSet.h"
#include "TerBossAttributeSet.generated.h"

/**
 * Compatibility boundary for existing boss Blueprints and reflected references.
 * New monster code should use UTerMonsterAttributeSet directly.
 */
UCLASS()
class TERGAME_API UBossAttributeSet : public UTerMonsterAttributeSet
{
	GENERATED_BODY()

public:
	UBossAttributeSet();
};
