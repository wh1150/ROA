#pragma once

#include "GameplayEffect.h"
#include "TerGE_PoiseDamage.generated.h"

/** Instant effect whose positive SetByCaller input is converted to Poise loss by UTerPoiseComponent. */
UCLASS()
class TERGAME_API UTerGE_PoiseDamage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGE_PoiseDamage();
};
