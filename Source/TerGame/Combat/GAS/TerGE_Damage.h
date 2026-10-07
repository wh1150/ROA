#pragma once

#include "GameplayEffect.h"
#include "TerGE_Damage.generated.h"

/** Executes source/target-aware damage calculation and emits IncomingDamage for target-side resolution. */
UCLASS()
class TERGAME_API UTerGE_Damage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGE_Damage();
};
