#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "World/Reset/TerWorldResetTypes.h"
#include "TerWorldResetSubsystem.generated.h"

class UMaterialInterface;

DECLARE_MULTICAST_DELEGATE_OneParam(FTerEnemySpawnHoldReleased, bool);

/** Optional appearance for enemies whose spawn was held: a dither front from Origin (e.g. after an area transition). */
struct FTerEnemySpawnAppearance
{
	TWeakObjectPtr<UMaterialInterface> Material;
	FVector Origin = FVector::ZeroVector;
	float Speed = 0.0f;
	float Band = 0.0f;
};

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
	/** Appearance is readable through GetReleaseAppearance only while OnEnemySpawnHoldReleased broadcasts. */
	void EndEnemySpawnHold(UObject* Owner, bool bResumeSpawning, const FTerEnemySpawnAppearance* Appearance = nullptr);
	bool IsEnemySpawnHeld() const { return bEnemySpawnHeld; }
	const FTerEnemySpawnAppearance* GetReleaseAppearance() const { return ReleaseAppearance.IsSet() ? &ReleaseAppearance.GetValue() : nullptr; }
	FTerEnemySpawnHoldReleased OnEnemySpawnHoldReleased;

private:
	TOptional<FTerEnemySpawnAppearance> ReleaseAppearance;
	// World-local placed-spawner paths survive sublevel removal without retaining actors/assets.
	TSet<FName> DefeatedEnemySpawners;
	TWeakObjectPtr<UObject> SpawnHoldOwner;
	bool bEnemySpawnHeld = false;
	bool bDispatchingReset = false;
};
