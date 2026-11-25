#include "World/Objective/TerObjectiveTargetRegistry.h"

#include "World/Objective/TerObjectiveTargetComponent.h"

void UTerObjectiveTargetRegistry::RegisterTarget(UTerObjectiveTargetComponent* Target)
{
	if (!IsValid(Target) || Target->TargetId.IsNone())
	{
		return;
	}
	TArray<TWeakObjectPtr<UTerObjectiveTargetComponent>>& Entries = Targets.FindOrAdd(Target->TargetId);
	if (!Entries.Contains(Target))
	{
		Entries.Add(Target);
		OnRegistryChanged.Broadcast();
	}
}

void UTerObjectiveTargetRegistry::UnregisterTarget(UTerObjectiveTargetComponent* Target)
{
	bool bChanged = false;
	for (auto It = Targets.CreateIterator(); It; ++It)
	{
		bChanged |= It.Value().RemoveAll([Target](const TWeakObjectPtr<UTerObjectiveTargetComponent>& Entry)
		{
			return Entry == Target || !Entry.IsValid();
		}) > 0;
		if (It.Value().IsEmpty())
		{
			It.RemoveCurrent();
		}
	}
	if (bChanged)
	{
		OnRegistryChanged.Broadcast();
	}
}

void UTerObjectiveTargetRegistry::FindTargets(FName TargetId,
	TArray<TWeakObjectPtr<UTerObjectiveTargetComponent>>& OutTargets) const
{
	OutTargets.Reset();
	if (const TArray<TWeakObjectPtr<UTerObjectiveTargetComponent>>* Entries = Targets.Find(TargetId))
	{
		for (const TWeakObjectPtr<UTerObjectiveTargetComponent>& Entry : *Entries)
		{
			if (Entry.IsValid())
			{
				OutTargets.Add(Entry);
			}
		}
	}
}
