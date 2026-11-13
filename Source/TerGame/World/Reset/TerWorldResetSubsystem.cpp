#include "World/Reset/TerWorldResetSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "World/Reset/TerWorldResetTags.h"

bool UTerWorldResetSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool UTerWorldResetSubsystem::RequestWorldReset(ETerWorldResetReason Reason)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client || World->bIsTearingDown || bDispatchingReset) return false;
	TGuardValue<bool> DispatchGuard(bDispatchingReset, true);
	DefeatedEnemySpawners.Reset();
	FTerWorldResetMessage Message;
	Message.World = World;
	Message.Reason = Reason;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerWorldResetTags::Message_Reset, Message);
	return true;
}

bool UTerWorldResetSubsystem::IsEnemyDefeated(FName SpawnerKey) const
{
	return DefeatedEnemySpawners.Contains(SpawnerKey);
}

void UTerWorldResetSubsystem::RecordEnemyDefeated(FName SpawnerKey)
{
	if (!SpawnerKey.IsNone() && GetWorld() && GetWorld()->GetNetMode() != NM_Client && !GetWorld()->bIsTearingDown)
	{
		DefeatedEnemySpawners.Add(SpawnerKey);
	}
}

bool UTerWorldResetSubsystem::BeginEnemySpawnHold(UObject* Owner)
{
	if (!IsValid(Owner) || bEnemySpawnHeld || !GetWorld() || GetWorld()->GetNetMode() == NM_Client)
	{
		return false;
	}
	SpawnHoldOwner = Owner;
	bEnemySpawnHeld = true;
	return true;
}

void UTerWorldResetSubsystem::EndEnemySpawnHold(UObject* Owner, bool bResumeSpawning, const FTerEnemySpawnAppearance* Appearance)
{
	if (!bEnemySpawnHeld || SpawnHoldOwner != Owner)
	{
		return;
	}
	SpawnHoldOwner.Reset();
	bEnemySpawnHeld = false;
	if (bResumeSpawning && Appearance)
	{
		ReleaseAppearance = *Appearance;
	}
	OnEnemySpawnHoldReleased.Broadcast(bResumeSpawning);
	ReleaseAppearance.Reset();
}
