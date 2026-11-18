#pragma once

#include "UObject/Interface.h"
#include "TerEventTrainingDummy.generated.h"

class APawn;

/** bCancelled is true when the attack was stopped or interrupted instead of finishing its montage. */
DECLARE_MULTICAST_DELEGATE_OneParam(FTerTrainingAttackEnded, bool /*bCancelled*/);

UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint))
class UTerEventTrainingDummy : public UInterface
{
	GENERATED_BODY()
};

/**
 * Native contract between the training receiver (TerGame) and a training dummy (TerEnemy).
 * The dummy performs only requested attacks through the normal enemy hit path; it owns no demo policy.
 */
class TERGAME_API ITerEventTrainingDummy
{
	GENERATED_BODY()

public:
	/** Starts the authored attack AttackId against Target. Returns false if it cannot start now. */
	virtual bool StartTrainingAttack(FName AttackId, APawn* Target) = 0;
	/** Authoring check: AttackId names a playable attack of this dummy. */
	virtual bool HasTrainingAttack(FName AttackId) const = 0;
	/** Stops a running training attack and returns to idle. Broadcasts OnTrainingAttackEnded(true) if one was running. */
	virtual void StopTrainingAttack() = 0;
	virtual bool IsTrainingAttackActive() const = 0;
	/** World-time seconds the demo waits before repeating a failed attempt. */
	virtual float GetTrainingRetryDelay() const = 0;
	virtual FTerTrainingAttackEnded& OnTrainingAttackEnded() = 0;
};
