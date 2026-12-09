#pragma once

#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "GameplayTagContainer.h"
#include "Engine/TimerHandle.h"
#include "World/Event/TerEventPlayerDetection.h"
#include "World/Spawn/TerSpawnAppearanceLock.h"
#include "World/Spawn/TerSummoningPawn.h"
#include "TerDropPod.generated.h"

class AAIController;
class ALevelSequenceActor;
class UAnimInstance;
class UAnimMontage;
class UBoxComponent;
class UTerSpawnAppearance_SpawnAnim;
class ATerDropPodDoor;
class UGeometryCollection;
class UStaticMeshComponent;
struct FGameplayEventData;

USTRUCT(BlueprintType)
struct FTerDropPodSummon
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Summon")
	TSubclassOf<APawn> EnemyClass;

	UPROPERTY(EditAnywhere, Category="Summon")
	TObjectPtr<UAnimMontage> ReadyMontage;
};

UCLASS(Blueprintable)
class TERGAME_API ATerDropPod : public APawn, public IAbilitySystemInterface, public ITerSummoningPawn,
	public ITerEventPlayerDetection
{
	GENERATED_BODY()

public:
	ATerDropPod();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	/** Replaces the intact visual with independent Chaos debris after placement, or on a standalone pod. */
	UFUNCTION(BlueprintCallable, Category="Drop Pod|Presentation")
	bool PlayExplosionPresentation(UGeometryCollection* FracturedPod);

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
#if WITH_EDITOR
	// The spawner's asset validation reads the authored summon slots.
	friend class ATerEnemySpawner;
#endif

	friend class ATerDropPodDoor;
	friend class UTerSpawnAppearance_SpawnAnim;

	virtual void InitializeSummoningContext(const FTerSummoningContext& Context) override;
	virtual bool ForceDetectPlayer(ATerCharacter* Player) override;

	enum class EAppearancePhase : uint8
	{
		Idle,
		Playing,
		Readying,
		Finished,
		Ending
	};

	UPROPERTY(VisibleAnywhere, Category="Abilities")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY(EditDefaultsOnly, Category="Summons")
	TArray<FTerDropPodSummon> Summons;

	UPROPERTY(EditDefaultsOnly, Category="Landing", meta=(ClampMin="0.0", Units="cm"))
	float LandingRadius = 350.0f;

	UPROPERTY(EditDefaultsOnly, Category="Landing", meta=(ClampMin="0.0"))
	float LandingPoiseDamage = 9999.0f;

	UPROPERTY(EditDefaultsOnly, Category="Landing", meta=(ClampMin="0.0", Units="cm"))
	float EnemyPushDistance = 250.0f;

	UPROPERTY(EditDefaultsOnly, Category="Landing", meta=(ClampMin="0.0", Units="s"))
	float EnemyPushDuration = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category="Door Blast", meta=(ClampMin="0.0"))
	float DoorDamage = 30.0f;

	UPROPERTY(EditDefaultsOnly, Category="Door Blast", meta=(ClampMin="0.0"))
	float DoorPoiseDamage = 100.0f;

	UPROPERTY(EditDefaultsOnly, Category="Door Blast", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag DoorReactionStage;

	UPROPERTY(EditDefaultsOnly, Category="Door Blast")
	bool bDoorCanBeGuarded = true;

	UPROPERTY(EditDefaultsOnly, Category="Door Blast", meta=(ClampMin="0.0", Units="s"))
	float DoorHitWindow = 0.30f;

	UPROPERTY(EditDefaultsOnly, Category="Door Blast", meta=(ClampMin="0.001", Units="s"))
	float DoorCheckInterval = 0.02f;

	UPROPERTY(EditDefaultsOnly, Category="Door Blast", meta=(Units="cm/s"))
	FVector DoorLaunchVelocity = FVector(100.0, 1650.0, 410.0);

	UPROPERTY(EditDefaultsOnly, Category="Door Blast")
	FVector DoorSpinDegreesPerSecond = FVector(-140.0, 95.0, 330.0);

	UPROPERTY(EditDefaultsOnly, Category="Door Blast")
	FTransform DoorRestTransform = FTransform(FRotator(-58.0, -76.0, 0.0), FVector(324.0, 1045.0, -74.0));

	/**
	 * Seconds the explosion debris stays before it dissolves; 0 keeps it until the pod is removed.
	 * The debris materials receive DissolveStartTime (world time, matches the material Time node) and DissolveDuration once;
	 * the material computes the fade. The debris is destroyed when the dissolve ends.
	 */
	UPROPERTY(EditDefaultsOnly, Category="Explosion", meta=(ClampMin="0.0", Units="s"))
	float DebrisLifetime = 10.0f;

	UPROPERTY(EditDefaultsOnly, Category="Explosion", meta=(ClampMin="0.01", Units="s"))
	float DebrisDissolveDuration = 2.0f;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;

	FTerSummoningContext SummoningContext;
	// Slot indices match Summons and remain stable after a corpse is removed.
	TArray<TWeakObjectPtr<APawn>> SpawnedSummons;
	TArray<TWeakObjectPtr<AAIController>> SummonControllers;
	TArray<TWeakObjectPtr<UAbilitySystemComponent>> SummonAbilitySystems;
	TArray<FDelegateHandle> SummonDeathHandles;
	TArray<FTerSpawnAppearanceLock> SummonLocks;
	TSet<int32> DeadSummons;
	TMap<int32, TPair<TWeakObjectPtr<UAnimInstance>, int32>> ReadyMontages;
	FSimpleDelegate AppearanceFinished;
	FDelegateHandle LandedHandle;
	FDelegateHandle DoorBlastHandle;
	static const FName DoorHitboxComponentTag;
	TWeakObjectPtr<ATerDropPodDoor> LaunchedDoor;
	TWeakObjectPtr<AActor> ExplosionDebris;
	TWeakObjectPtr<UStaticMeshComponent> AttachedDoor;
	// Appearance can end the attack while the detached door continues its physical flight.
	FTimerHandle DoorCheckTimer;
	FTimerHandle StartDelayTimer;
	EAppearancePhase Phase = EAppearancePhase::Idle;
	uint64 AppearanceGeneration = 0;
	bool bSummonsRegistered = false;
	bool bStartingReadyMontages = false;
	bool bReportedDead = false;
	bool bLandedHandled = false;
	bool bDoorBlastHandled = false;
	bool bExplosionPresentationPlayed = false;

	bool BeginAppearance(const UTerSpawnAppearance_SpawnAnim& Definition, FSimpleDelegate OnFinished, bool bSkip);
	bool SpawnSummons(const FTransform& SpawnTransform, bool bLock, uint64 Generation);
	bool CreateSequence(const UTerSpawnAppearance_SpawnAnim& Definition, const FTransform& Origin, uint64 Generation);
	bool IsCurrent(uint64 Generation) const;
	bool IsCurrentSummon(uint64 Generation, int32 Index, const APawn* Enemy) const;
	void FailAppearance(const TCHAR* Reason);

	void PlaySequence(uint64 Generation);

	UFUNCTION()
	void HandleSequenceFinished();

	void HandleAppearanceTimeout();
	void FinishSequence(bool bJump, uint64 Generation);
	void StopSequence();
	void StartReadyMontages(uint64 Generation);
	void StopReadyMontage(int32 Index);
	void HandleReadyMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 Index, uint64 Generation);
	void TryFinishReadying(uint64 Generation);
	void ReleaseSummons(bool bNotifySpawner, uint64 Generation);

	void HandleLanded(const FGameplayEventData* Payload);
	void HandleDoorBlast(const FGameplayEventData* Payload);
	void CreateDetachedDoor(bool bLaunch);
	void HideAttachedDoor() const;
	bool ResolvePlacementOverlaps(AActor& PlacedActor, uint64 Generation, bool bPlayerOnly);
	void HandleSummonDead(const FGameplayTag Tag, int32 Count, int32 Index, uint64 Generation);
	void TryReportDead();

	UFUNCTION()
	void HandleSummonDestroyed(AActor* Actor);

	UFUNCTION()
	void HandleSummonControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);
};
