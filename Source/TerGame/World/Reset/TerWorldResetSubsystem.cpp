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
	FTerWorldResetMessage Message;
	Message.World = World;
	Message.Reason = Reason;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerWorldResetTags::Message_Reset, Message);
	return true;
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

void UTerWorldResetSubsystem::EndEnemySpawnHold(UObject* Owner, bool bResumeSpawning)
{
	if (!bEnemySpawnHeld || SpawnHoldOwner != Owner)
	{
		return;
	}
	SpawnHoldOwner.Reset();
	bEnemySpawnHeld = false;
	OnEnemySpawnHoldReleased.Broadcast(bResumeSpawning);
}
