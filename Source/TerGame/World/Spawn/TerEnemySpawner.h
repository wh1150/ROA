#pragma once

#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"
#include "UObject/PrimaryAssetId.h"
#include "World/Spawn/TerDeathDropSource.h"
#include "World/Spawn/TerSpawnAppearanceLock.h"
#include "TerEnemySpawner.generated.h"

class AAIController;
class AController;
class APawn;
class UAbilitySystemComponent;
class ATerCharacter;
class UMaterialInterface;
class UTerEnemySpawnPreviewComponent;
class UTerExperienceDefinition;
class UTerItemDefinition;
class UTerWorldProgressComponent;
class UTerSpawnAppearanceDefinition;
class UTerTransitionDitherComponent;
struct FTerWorldResetMessage;
struct FStreamableHandle;

UENUM(BlueprintType)
enum class ETerEnemySpawnResult : uint8
{
	Pending,
	CombatReady,
	AlreadyDefeated,
	Failed
};

DECLARE_MULTICAST_DELEGATE_OneParam(FTerEnemySpawnStateChanged, class ATerEnemySpawner*);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerSpawnedEnemyDefeated, APawn*, Enemy);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerSpawnedEnemyCombatReady, APawn*, Enemy);

USTRUCT()
struct FTerEnemyDropEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Drop")
	TObjectPtr<UTerItemDefinition> Item;

	UPROPERTY(EditAnywhere, Category="Drop", meta=(ClampMin="1"))
	int32 Quantity = 1;

	UPROPERTY(EditAnywhere, Category="Drop", meta=(ClampMin="0.0", ClampMax="1.0"))
	float Probability = 1.0f;

	/** Number of successful releases across respawns. Zero is unlimited. */
	UPROPERTY(EditAnywhere, Category="Drop", meta=(ClampMin="0"))
	int32 MaxTotalCount = 0;
};

/** One placed spawner owns one enemy, including its corpse and AI controller. */
UCLASS(Blueprintable)
class TERGAME_API ATerEnemySpawner : public AActor
{
	GENERATED_BODY()

public:
	ATerEnemySpawner();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;

	UFUNCTION(BlueprintPure, Category="Ter|Enemy Spawner")
	bool IsCompleted() const;

	/** Accepted requests survive caller cancellation; cancelling a Dialogue does not undo world changes. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Enemy Spawner")
	ETerEnemySpawnResult RequestSpawn();

	UFUNCTION(BlueprintPure, Category="Ter|Enemy Spawner")
	ETerEnemySpawnResult GetSpawnResult() const;

	/** Appearance completion releases readiness. Rejects stale pawns and active appearances. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Enemy Spawner")
	void NotifyCombatReady(APawn* Enemy);

	/** Asks the combat-ready enemy to detect Player through ITerEventPlayerDetection. Logs and returns false when the enemy cannot. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Enemy Spawner")
	bool ForceDetectSpawnedEnemy(ATerCharacter* Player);

	UPROPERTY(BlueprintAssignable, Category="Ter|Enemy Spawner")
	FTerSpawnedEnemyCombatReady OnSpawnedEnemyCombatReady;

	/** Native request observers: readiness, recorded defeat, failure, reset or teardown. */
	FTerEnemySpawnStateChanged OnSpawnStateChanged;

	UFUNCTION(BlueprintPure, Category="Ter|Enemy Spawner")
	APawn* GetSpawnedEnemy() const { return SpawnedEnemy; }

	/** Actual death, on the next tick after recording. Pending events are cancelled by reset/EndPlay/enemy Destroy. */
	UPROPERTY(BlueprintAssignable, Category="Ter|Enemy Spawner")
	FTerSpawnedEnemyDefeated OnSpawnedEnemyDefeated;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

private:
	friend TERGAME_API ATerItemPickupActor* ReleaseDeathDrop(AActor* Source, USceneComponent* AnchorComponent, FName SocketName);

	UPROPERTY(EditAnywhere, Category="Ter|Enemy Spawner|Drop")
	TArray<FTerEnemyDropEntry> DropEntries;

	/** Number of selected entries per enemy. Zero is unlimited. */
	UPROPERTY(EditAnywhere, Category="Ter|Enemy Spawner|Drop", meta=(ClampMin="0"))
	int32 MaxItemsPerKill = 0;

	UPROPERTY(EditAnywhere, Category="Ter|Enemy Spawner|Drop")
	TSubclassOf<ATerItemPickupActor> DropPickupClass;

	UPROPERTY(EditAnywhere, Category="Ter|Enemy Spawner")
	TSoftClassPtr<APawn> EnemyClass;

	UPROPERTY(EditAnywhere, Category="Objective")
	FName ObjectiveTargetId;

	/** Base Blueprint supplies the default; an empty value disables ordinary spawn appearance. */
	UPROPERTY(EditAnywhere, Category="Ter|Enemy Spawner")
	TSoftObjectPtr<UTerSpawnAppearanceDefinition> SpawnAppearance;

	/** Replay the configured appearance when this spawner creates a Pawn in response to a world reset. */
	UPROPERTY(EditAnywhere, Category="Ter|Enemy Spawner")
	bool bReplayAppearanceOnReset = true;

	/** Relative to the spawner. Also drives the editor preview. */
	UPROPERTY(EditAnywhere, Category="Ter|Enemy Spawner", meta=(MakeEditWidget=true))
	FTransform SpawnTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, Category="Ter|Enemy Spawner")
	bool bNeverRespawnAfterDefeat = false;

	UPROPERTY(EditAnywhere, Category="Ter|Enemy Spawner")
	bool bWaitForEventSpawn = false;

	UPROPERTY(Transient)
	TObjectPtr<APawn> SpawnedEnemy;

	UPROPERTY(Transient)
	TObjectPtr<AAIController> SpawnedController;

	UPROPERTY(Transient)
	TObjectPtr<UTerWorldProgressComponent> ProgressComponent;

#if WITH_EDITORONLY_DATA
	UPROPERTY(Transient)
	TObjectPtr<UTerEnemySpawnPreviewComponent> SpawnPreview;
#endif

	void HandleExperienceReady(const UTerExperienceDefinition* Experience, uint64 Generation);
	void BeginEnemyClassLoad();
	void UpdateEditorPreview();
	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void ProcessSpawnRequest();
	void HandleSpawnHoldReleased(bool bResumeSpawning);
	void DestroySpawnedEnemy();
	void UnbindEnemyDeath();
	void HandleEnemyDeath(FGameplayTag Tag, int32 NewCount);
	void FailSpawn();
	void NotifySpawnStateChanged();

	bool HasLimitedDropEntries() const;
	void AssignDeathDrop(APawn* Enemy);
	void ClearDeathDropReservations();
	TSet<FPrimaryAssetId> TakeDeathDropReservation(AActor* Enemy);
	TSet<FPrimaryAssetId> BeginDeathDropRelease(AActor* Enemy, FGuid& OutSpawnerId, uint64& OutSnapshotGeneration);
	void FinishDeathDropRelease(const TSet<FPrimaryAssetId>& ReleasedItems, FGuid SpawnerId,
		uint64 DropSnapshotGeneration, bool bPickupSpawned);

	TMap<TWeakObjectPtr<AActor>, TSet<FPrimaryAssetId>> ReservedDropItemsByEnemy;
	TMap<FPrimaryAssetId, int32> ReleasingDropItems;

	UFUNCTION()
	void HandleDropSourceDestroyed(AActor* Actor);

	UFUNCTION()
	void HandleDropSourceEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);

	UFUNCTION()
	void HandleProgressResolved(bool bCompleted);

	UFUNCTION()
	void HandleSpawnedEnemyDestroyed(AActor* Actor);

	UFUNCTION()
	void HandleEnemyControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	/** Appearance handed over by a spawn hold release (area transition), used by the spawn that release started. */
	TWeakObjectPtr<UMaterialInterface> AppearanceMaterial;
	FVector AppearanceOrigin = FVector::ZeroVector;
	float AppearanceSpeed = 0.0f;
	float AppearanceBand = 0.0f;
	UTerTransitionDitherComponent* ApplyReleaseAppearance(APawn* Enemy);
	void BeginSpawnAppearance(APawn* Enemy, bool bSummoningPawn, bool bResetSpawn);
	bool IsCurrentAppearance(uint64 Generation, const APawn* Enemy) const;
	void HandleAppearanceTimeout(uint64 Generation, TWeakObjectPtr<APawn> Enemy,
		TWeakObjectPtr<const UTerSpawnAppearanceDefinition> Definition);
	void FinishSpawnAppearance(uint64 Generation);
	void InvalidateSpawnAppearance();

	FTimerHandle AppearanceTimer;
	uint64 AppearanceGeneration = 0;
	bool bAppearanceInProgress = false;
	FTerSpawnAppearanceLock AppearanceLock;

	TWeakObjectPtr<UAbilitySystemComponent> EnemyAbilitySystem;
	FDelegateHandle EnemyDeathHandle;
	FGameplayMessageListenerHandle ResetListener;
	FTimerHandle DeferredResetTimer;
	FTimerHandle DeferredDefeatTimer;
	TSharedPtr<FStreamableHandle> EnemyClassLoad;
	FName RuntimeSpawnerKey;
	uint64 PlayGeneration = 0;
	bool bEnemyClassReady = false;
	bool bEnemyClassLoadFailed = false;
	bool bExperienceReady = false;
	bool bProgressResolved = false;
	bool bInitialized = false;
	bool bResetRequested = false;
	bool bProcessingSpawn = false;
	bool bDeathNotified = false;
	bool bEndingPlay = false;
	bool bEventSpawnRequested = false;
	bool bCombatReady = false;
	bool bSpawnFailed = false;
	bool bDispatchingReset = false;
};
