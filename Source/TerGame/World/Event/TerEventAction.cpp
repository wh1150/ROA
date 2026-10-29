#include "World/Event/TerEventAction.h"

UWorld* UTerEventAction::GetWorld() const
{
	if (HasAnyFlags(RF_ClassDefaultObject) || !GetOuter())
	{
		return nullptr;
	}

	return GetOuter()->GetWorld();
}

bool UTerEventAction::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	return false;
}
