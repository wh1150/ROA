#pragma once

#include "GameplayEffect.h"
#include "TerGE_ItemHeal.generated.h"

/** Instant Health recovery driven by Ter.Item.Data.HealAmount. */
UCLASS()
class TERGAME_API UTerGE_ItemHeal : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGE_ItemHeal();
};
