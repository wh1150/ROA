#pragma once

#include "GameplayEffect.h"
#include "TerGE_ArmorDamage.generated.h"

/** Data-only spec carrying per-type monster armor break counts through SetByCaller values. */
UCLASS()
class TERGAME_API UTerGE_ArmorDamage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGE_ArmorDamage();
};
