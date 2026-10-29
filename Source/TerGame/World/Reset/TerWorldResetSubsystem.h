#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "World/Reset/TerWorldResetTypes.h"
#include "TerWorldResetSubsystem.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FTerEnemySpawnHoldReleased, bool);

/** Owns world-local reset-cycle defeats. Callers own cover and player-readiness barriers. */
UCLASS(BlueprintType)
class TERGAME_API UTerWorldResetSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

	/** Invoke under screen cover. A spawn hold permits removing enemies before replacing the player. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|World Reset")
	bool RequestWorldReset(ETerWorldResetReason Reason);
	bool IsEnemyDefeated(FName SpawnerKey) const;
	void RecordEnemyDefeated(FName SpawnerKey);
	bool BeginEnemySpawnHold(UObject* Owner);
	void EndEnemySpawnHold(UObject* Owner, bool bResumeSpawning);
	bool IsEnemySpawnHeld() const { return bEnemySpawnHeld; }
	FTerEnemySpawnHoldReleased OnEnemySpawnHoldReleased;

private:
	// World-local placed-spawner paths survive sublevel removal without retaining actors/assets.
	TSet<FName> DefeatedEnemySpawners;
	TWeakObjectPtr<UObject> SpawnHoldOwner;
	bool bEnemySpawnHeld = false;
	bool bDispatchingReset = false;
};
