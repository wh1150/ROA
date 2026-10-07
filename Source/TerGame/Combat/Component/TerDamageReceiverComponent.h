#pragma once

#include "Components/ActorComponent.h"
#include "TerDamageReceiverComponent.generated.h"

struct FTerDamageContext;

/** Receives and resolves incoming combat damage. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerDamageReceiverComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Damage resolution is added with FTerDamageContext; the empty foundation rejects requests for now. */
	bool ReceiveDamage(const FTerDamageContext& Context);
};
