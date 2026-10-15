#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerSmokeGrenade.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class UNiagaraComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTextureRenderTarget2D;
class UTerFluidInteractionReceiverComponent;

/** Local, density-source-driven FluidNinja smoke. No gameplay concealment or damage. */
UCLASS(Blueprintable)
class TERGAME_API ATerSmokeGrenade : public AActor
{
	GENERATED_BODY()
public:
	ATerSmokeGrenade();
	virtual void Tick(float DeltaSeconds) override;

	/** Call after spawning to launch with a world-space velocity (cm/s). */
	UFUNCTION(BlueprintCallable, Category="Ter|Smoke Grenade") void Launch(FVector WorldVelocity);
	/** Also usable by an external projectile's impact event. */
	UFUNCTION(BlueprintCallable, Category="Ter|Smoke Grenade") void StartAtLocation(FVector GroundLocation);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Smoke Grenade", meta=(ExposeOnSpawn="true"))
	TObjectPtr<UObject> SmokePreset;
	/** Full simulation dimensions in meters, independent of Actor Scale. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Smoke Grenade", meta=(ExposeOnSpawn="true", Units="m"))
	FVector SmokeArea = FVector(32,32,4);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Smoke Grenade", meta=(ClampMin="0", Units="s", ExposeOnSpawn="true"))
	float WaitTime = 1.0f;
	/** Supply duration after the fuse. Remaining smoke fades for FadeOutTime afterward. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Smoke Grenade", meta=(ClampMin="0.1", Units="s", ExposeOnSpawn="true"))
	float Duration = 6.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Smoke Grenade", meta=(ClampMin="0.1", Units="s"))
	float FadeOutTime = 4.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Smoke Grenade", meta=(ClampMin="0.1", Units="s"))
	float SpreadTime = 3.0f;
	/** Maximum source radius, clamped inside SmokeArea. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Smoke Grenade", meta=(ClampMin="20", Units="cm"))
	float SmokeRadius = 1200.0f;
	/** Multiplier on the selected preset's density supply. 1 preserves its density. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Smoke Grenade", meta=(ClampMin="0"))
	float EmissionStrength = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Smoke Grenade")
	FVector InitialVelocity = FVector(600,0,250);
	/** Enable for a placed, already landed smoke source; disable for a thrown grenade. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Smoke Grenade")
	bool bStartOnGround = false;
	UPROPERTY(EditDefaultsOnly, Category="Ter|Smoke Grenade|Assets") TSubclassOf<AActor> NinjaLiveClass;
	UPROPERTY(EditDefaultsOnly, Category="Ter|Smoke Grenade|Assets") TObjectPtr<UMaterialInterface> SourceMaterial;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Ter|Smoke Grenade") TObjectPtr<AActor> SpawnedNinja;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Ter|Smoke Grenade") TObjectPtr<UTextureRenderTarget2D> SourceRenderTarget;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Ter|Smoke Grenade") float SmokeAge = -1.0f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Ter|Smoke Grenade") float Emission = 0.0f;
	/** Registered automatically; attacks discover the landed runtime smoke without level references. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Smoke Grenade") TObjectPtr<UTerFluidInteractionReceiverComponent> FluidReceiver;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION() void OnGrenadeHit(UPrimitiveComponent* HitComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);
	bool CreateFluid();
	void BindSource();
	void UpdateSource(float Radius, float Strength);
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Collision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProjectileMovementComponent> Movement;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> NinjaComponent;
	UPROPERTY(Transient) TObjectPtr<UObject> RuntimePreset;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SourceMID;
	UPROPERTY(Transient) TMap<TObjectPtr<UMaterialInstanceDynamic>, float> OutputDensityDefaults;
	FVector SmokeCenter = FVector::ZeroVector;
	float FlightAge = 0;
	float BaseAccumulation = 0.85f;
	bool bLanded = false;
	bool bFluidReady = false;
};
