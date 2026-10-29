#include "World/Event/TerEventAction_StartBossCombat.h"

#include "Boss/TerBossAIController.h"
#include "GameFramework/Pawn.h"
#include "TerLogChannels.h"
#include "World/Spawn/TerEnemySpawner.h"

bool UTerEventAction_StartBossCombat::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	if (!IsValid(Spawner) || Spawner->IsActorBeingDestroyed() || Spawner->GetWorld() != Context.World)
	{
		UE_LOG(LogTer, Warning, TEXT("Event action %s: spawner is missing or unavailable in this World."), *GetPathName());
		return false;
	}

	APawn* Enemy = Spawner->GetSpawnedEnemy();
	if (!IsValid(Enemy) || Enemy->IsActorBeingDestroyed())
	{
		UE_LOG(LogTer, Warning, TEXT("Event action %s: spawner %s has no spawned enemy; combat request skipped."),
			*GetPathName(), *GetPathNameSafe(Spawner));
		return false;
	}

	ABossAIController* BossController = Cast<ABossAIController>(Enemy->GetController());
	if (!IsValid(BossController))
	{
		UE_LOG(LogTer, Warning, TEXT("Event action %s: enemy %s does not have a BossAIController."),
			*GetPathName(), *GetPathNameSafe(Enemy));
		return false;
	}

	if (!IsValid(Context.PlayerPawn) || Context.PlayerPawn->IsActorBeingDestroyed())
	{
		UE_LOG(LogTer, Warning, TEXT("Event action %s: entering player pawn is no longer available."), *GetPathName());
		return false;
	}

	BossController->StartCombat(Context.PlayerPawn);
	return true;
}
