#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "TerObjectiveTargetRegistry.generated.h"

class UTerObjectiveTargetComponent;

DECLARE_MULTICAST_DELEGATE(FTerObjectiveRegistryChanged);

/** World-local weak targets. Progress and marker presentation belong to their own owners. */
UCLASS()
class TERGAME_API UTerObjectiveTargetRegistry : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void RegisterTarget(UTerObjectiveTargetComponent* Target);
	void UnregisterTarget(UTerObjectiveTargetComponent* Target);
	void FindTargets(FName TargetId, TArray<TWeakObjectPtr<UTerObjectiveTargetComponent>>& OutTargets) const;

	FTerObjectiveRegistryChanged OnRegistryChanged;

private:
	TMap<FName, TArray<TWeakObjectPtr<UTerObjectiveTargetComponent>>> Targets;
};
