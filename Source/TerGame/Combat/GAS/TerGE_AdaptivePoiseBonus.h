#pragma once

#include "GameplayEffect.h"
#include "TerGE_AdaptivePoiseBonus.generated.h"

/** One adaptive interval's additive MaxPoise bonus; the component updates its magnitude. */
UCLASS()
class TERGAME_API UTerGE_AdaptivePoiseBonus : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGE_AdaptivePoiseBonus();
};
