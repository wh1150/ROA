#include "World/Event/TerEventAction_Spawn.h"

#include "TerLogChannels.h"
#include "World/Spawn/TerEnemySpawner.h"

bool UTerEventAction_Spawn::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	if (Spawners.IsEmpty())
	{
		UE_LOG(LogTer, Warning, TEXT("Event action %s: Spawn requires at least one spawner."), *GetPathName());
		return false;
	}
	for (ATerEnemySpawner* Spawner : Spawners)
	{
		if (!IsValid(Spawner) || Spawner->IsActorBeingDestroyed() || Spawner->GetWorld() != Context.World
			|| !Spawner->HasAuthority() || Spawner->GetSpawnResult() == ETerEnemySpawnResult::Failed)
		{
			UE_LOG(LogTer, Warning, TEXT("Event action %s: Spawn has an unavailable or foreign-world spawner."), *GetPathName());
			return false;
		}
	}
	bool bAccepted = true;
	for (ATerEnemySpawner* Spawner : Spawners)
	{
		if (!IsValid(Spawner) || Spawner->IsActorBeingDestroyed()
			|| Spawner->RequestSpawn() == ETerEnemySpawnResult::Failed)
		{
			UE_LOG(LogTer, Warning, TEXT("Event action %s: spawner %s rejected Spawn."), *GetPathName(), *GetPathNameSafe(Spawner));
			bAccepted = false;
		}
	}
	return bAccepted;
}
