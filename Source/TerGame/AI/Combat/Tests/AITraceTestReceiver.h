#pragma once

#include "AI/Combat/AIAttackTraceComponent.h"
#include "AITraceTestReceiver.generated.h"

// Reflected only so automation can observe the same delegates used by gameplay.
UCLASS(Transient)
class UAITraceTestReceiver : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(Transient)
	TObjectPtr<UAIAttackTraceComponent> Trace;

	TArray<FHitResult> Hits;
	TArray<FName> HitIds;
	TArray<bool> WindowStates;
	bool bLastCanBeGuarded = false;
	bool bEndAttackOnHit = false;

	UFUNCTION()
	void ReceiveHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded)
	{
		Hits.Add(Hit);
		HitIds.Add(HitId);
		bLastCanBeGuarded = bCanBeGuarded;
		if (bEndAttackOnHit && Trace) { Trace->EndAttack(); }
	}

	UFUNCTION()
	void ReceiveWindow(bool bActive) { WindowStates.Add(bActive); }
};
