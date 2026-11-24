#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

class AAIController;
class UAIPerceptionComponent;
class UAbilitySystemComponent;
class UBrainComponent;

/** Holds the AI state for one appearing Pawn. The caller owns validity and cancellation. */
struct TERGAME_API FTerSpawnAppearanceLock
{
	bool Begin(UAbilitySystemComponent& ASC, TFunctionRef<AAIController*()> GetController,
		TFunctionRef<bool()> IsCurrent);
	bool End(UAbilitySystemComponent* ASC, TFunctionRef<bool()> IsCurrent);

	/** Forget the state when the Pawn is being discarded. */
	void Reset();

private:
	TWeakObjectPtr<UBrainComponent> Brain;
	TWeakObjectPtr<UAIPerceptionComponent> Perception;
	bool bRestoreSight = false;
};
