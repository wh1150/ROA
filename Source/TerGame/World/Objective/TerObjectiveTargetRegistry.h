#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "TerObjectiveTargetRegistry.generated.h"

class UTerObjectiveTargetComponent;

DECLARE_MULTICAST_DELEGATE(FTerObjectiveTargetsChanged);

/** Weak, world-local level targets. Objective progress remains in the PlayerState tracker. */
UCLASS()
class TERGAME_API UTerObjectiveTargetRegistry : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void RegisterTarget(UTerObjectiveTargetComponent* Target);
	void UnregisterTarget(UTerObjectiveTargetComponent* Target);
	TArray<UTerObjectiveTargetComponent*> FindTargets(FName TargetId) const;
	FTerObjectiveTargetsChanged OnTargetsChanged;

private:
	TMap<FName, TArray<TWeakObjectPtr<UTerObjectiveTargetComponent>>> Targets;
};
