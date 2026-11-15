#include "World/Objective/TerObjectiveTargetRegistry.h"

#include "World/Objective/TerObjectiveTargetComponent.h"

void UTerObjectiveTargetRegistry::RegisterTarget(UTerObjectiveTargetComponent* Target)
{
	if (!IsValid(Target) || Target->TargetId.IsNone())
	{
		return;
	}
	Targets.FindOrAdd(Target->TargetId).AddUnique(Target);
	OnTargetsChanged.Broadcast();
}

void UTerObjectiveTargetRegistry::UnregisterTarget(UTerObjectiveTargetComponent* Target)
{
	if (TArray<TWeakObjectPtr<UTerObjectiveTargetComponent>>* Group = Targets.Find(Target->TargetId))
	{
		Group->Remove(Target);
		if (Group->IsEmpty())
		{
			Targets.Remove(Target->TargetId);
		}
		OnTargetsChanged.Broadcast();
	}
}

TArray<UTerObjectiveTargetComponent*> UTerObjectiveTargetRegistry::FindTargets(FName TargetId) const
{
	TArray<UTerObjectiveTargetComponent*> Result;
	if (const TArray<TWeakObjectPtr<UTerObjectiveTargetComponent>>* Group = Targets.Find(TargetId))
	{
		for (const TWeakObjectPtr<UTerObjectiveTargetComponent>& WeakTarget : *Group)
		{
			if (UTerObjectiveTargetComponent* Target = WeakTarget.Get())
			{
				Result.Add(Target);
			}
		}
	}
	return Result;
}
