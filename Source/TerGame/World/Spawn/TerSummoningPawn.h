#pragma once

#include "Delegates/Delegate.h"
#include "UObject/Interface.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "TerSummoningPawn.generated.h"

class APawn;
class UTerObjectiveTargetComponent;

struct FTerSummoningContext
{
	TDelegate<void(APawn&)> AssignDeathDrop;
	TDelegate<void(APawn&)> ReleaseDropReservation;
	TWeakObjectPtr<UTerObjectiveTargetComponent> SpawnerObjective;
};

/** Marks a spawn target that summons other actors and can spawn without an AI controller. */
UINTERFACE(BlueprintType, Blueprintable)
class TERGAME_API UTerSummoningPawn : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API ITerSummoningPawn
{
	GENERATED_BODY()

public:
	virtual void InitializeSummoningContext(const FTerSummoningContext& Context)
	{
	}
};
