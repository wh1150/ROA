#pragma once

#include "CoreMinimal.h"

/** Owned by one drone attack; passed only through synchronous damage requests. */
struct FTerDroneParryAttackState
{
	TWeakObjectPtr<const UObject> Defender;
	uint64 GuardGeneration = 0;
};

/** Player-owned continuity across drone attacks. No timers or per-hit allocations. */
struct FTerDroneParryChain
{
	void Reset()
	{
		++GuardGeneration;
		LastParryTime = -1.0;
		LastBulletInterval = 0.0;
	}

	bool CanContinue(const FTerDroneParryAttackState& Attack, const UObject* Defender,
		double Now, bool bGuardHeld, uint32 InputSerial)
	{
		if (!bGuardHeld || GuardInputSerial != InputSerial)
		{
			Reset();
			GuardInputSerial = InputSerial;
		}
		if (!bGuardHeld) return false;
		// An attack already parried keeps its remaining hits even when the link window expires.
		return (Attack.Defender.Get() == Defender && Attack.GuardGeneration == GuardGeneration)
			|| (LastParryTime >= 0.0 && Now < LastParryTime + LastBulletInterval * 1.5);
	}

	void Record(FTerDroneParryAttackState& Attack, const UObject* Defender, double Now, double BulletInterval)
	{
		Attack.Defender = Defender;
		Attack.GuardGeneration = GuardGeneration;
		LastParryTime = Now;
		LastBulletInterval = BulletInterval;
	}

private:
	uint64 GuardGeneration = 1;
	uint32 GuardInputSerial = 0;
	double LastParryTime = -1.0;
	double LastBulletInterval = 0.0;
};
