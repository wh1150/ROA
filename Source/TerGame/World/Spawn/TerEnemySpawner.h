#pragma once

#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"
#include "TerEnemySpawner.generated.h"

class AAIController;
class AController;
class APawn;
class UAbilitySystemComponent;
class UMaterialInterface;
class UTerEnemySpawnPreviewComponent;
class UTerExperienceDefinition;
class UTerWorldProgressComponent;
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

	/** Future appearance effects may defer this call until their final frame. Rejects stale pawns. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Enemy Spawner")
	void NotifyCombatReady(APawn* Enemy);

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
	UPROPERTY(EditAnywhere, Category="Ter|Enemy Spawner")
	TSoftClassPtr<APawn> EnemyClass;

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
	void ApplyReleaseAppearance(APawn* Enemy);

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
