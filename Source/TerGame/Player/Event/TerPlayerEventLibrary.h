#pragma once

#include "Abilities/GameplayAbilityTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerPlayerEventLibrary.generated.h"

/** Gameplay notifications, delivered locally to the authoritative PlayerState ASC. No RPC or state mutation. */
UCLASS()
class TERGAME_API UTerPlayerEventLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintPure, Category="Ter|Player|Events")
	static int32 GetBurstFollowUpStage(const FGameplayEventData& Payload);

	UFUNCTION(BlueprintPure, Category="Ter|Player|Events")
	static float GetBurstHealthDamage(const FGameplayEventData& Payload);

	/** Accepts a player Pawn, PlayerState or Controller. True means delivered, regardless of listener count. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Player|Events")
	static bool SendPlayerGameplayEvent(AActor* PlayerContext, FGameplayTag EventTag, const FGameplayEventData& Payload);
};
