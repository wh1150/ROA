#pragma once

#include "Combat/Damage/TerDamageable.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerBreakableActor.generated.h"

class AGeometryCollectionActor;
class UGeometryCollection;
class UNiagaraSystem;
class USoundBase;
class UStaticMeshComponent;
struct FTerWorldResetMessage;

UCLASS(Blueprintable)
class TERGAME_API ATerBreakableActor : public AActor, public ITerDamageable
{
	GENERATED_BODY()

public:
	ATerBreakableActor();

	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void RestoreIntact();
	void DestroyDebris();
	void SpawnDebris(
		UWorld& World, const FTransform& MeshTransform, const FVector& PushDirection, const FVector* SweepImpactPoint);

	UPROPERTY(VisibleAnywhere, Category="Breakable")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(EditDefaultsOnly, Category="Breakable|Debris")
	TArray<TObjectPtr<UGeometryCollection>> FracturedVariants;

	/** Base outward speed of the debris, in cm/s. */
	UPROPERTY(EditDefaultsOnly, Category="Breakable|Debris", meta=(ClampMin="0.0"))
	float BurstSpeed = 300.0f;

	/** On a swept hit, the farthest piece gets an outward speed of BurstSpeed * (1 - BurstFalloff). */
	UPROPERTY(EditDefaultsOnly, Category="Breakable|Debris", meta=(ClampMin="0.0", ClampMax="1.0"))
	float BurstFalloff = 0.5f;

	/** Speed added along the horizontal hit direction, in cm/s. */
	UPROPERTY(EditDefaultsOnly, Category="Breakable|Debris", meta=(ClampMin="0.0"))
	float PushSpeed = 250.0f;

	/** Upward speed of a directional hit, in cm/s. */
	UPROPERTY(EditDefaultsOnly, Category="Breakable|Debris", meta=(ClampMin="0.0"))
	float LiftSpeed = 150.0f;

	/** Angular speed of a directional hit, in rad/s. */
	UPROPERTY(EditDefaultsOnly, Category="Breakable|Debris", meta=(ClampMin="0.0"))
	float SpinSpeed = 4.0f;

	/**
	 * At 0, debris persists until a world reset or this actor's EndPlay.
	 * If positive, debris starts dissolving after that many seconds and is removed
	 * DebrisDissolveDuration seconds after the dissolve starts.
	 */
	UPROPERTY(EditDefaultsOnly, Category="Breakable|Debris", meta=(ClampMin="0.0", Units="s"))
	float DebrisLifetime = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category="Breakable|Debris", meta=(ClampMin="0.0", Units="s"))
	float DebrisDissolveDuration = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="Breakable|Effects")
	TObjectPtr<USoundBase> BreakSound;

	UPROPERTY(EditDefaultsOnly, Category="Breakable|Effects")
	TObjectPtr<UNiagaraSystem> BreakVFX;

	UPROPERTY(Transient)
	TWeakObjectPtr<AGeometryCollectionActor> SpawnedDebris;

	FGameplayMessageListenerHandle ResetListener;
	bool bBroken = false;
};
