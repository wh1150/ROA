#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerShieldProjectileTestActor.generated.h"

class UAbilitySystemComponent;
class UArrowComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTerPlayerShieldVFXComponent;
class UTerShieldLaunchPreviewComponent;

/** Placeable shield test emitter. Ten persistent mesh slots; no per-shot actors or components. */
UCLASS(Blueprintable)
class TERGAME_API ATerShieldProjectileTestActor : public AActor
{
	GENERATED_BODY()

public:
	ATerShieldProjectileTestActor();
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Empty selects local player 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Target")
	TObjectPtr<AActor> TargetActor;

	/** Retained for existing Blueprint references. Impacts now use the player's collision. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Target", meta=(ClampMin="1", Units="cm"))
	float TargetShieldRadius = 130.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Firing")
	bool bAutoFire = true;

	/** True aims at the target once at launch. False fires parallel along local +X (the arrow), without aiming. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Firing")
	bool bAimAtTarget = true;

	/** Bursts per second; 2 with SpheresPerBurst=2 fires four spheres per second. Zero pauses emission. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Firing", meta=(ClampMin="0"))
	float FireRate = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Firing", meta=(ClampMin="1", ClampMax="10"))
	int32 SpheresPerBurst = 1;

	/** Uniform random disk in the actor's local Y/Z plane; zero uses the actor origin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Firing", meta=(ClampMin="0", Units="cm"))
	float SpawnRadius = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Projectile", meta=(ClampMin="1", Units="cm/s"))
	float SphereSpeed = 700.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Projectile", meta=(ClampMin="1", Units="cm"))
	float SphereRadius = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Projectile", meta=(ClampMin="0"))
	float DamagePerSphere = 5.0f;

	/** Attack identity sent with each hit, e.g. Ter.Attack.Crunch.Punch. Empty tests the player AttackType path. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Attack", meta=(Categories="Ter.Attack"))
	FGameplayTag AttackTag;

	/** Used by the shield hit profile only when AttackTag is empty (player Weak / Strong / Burst). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Attack")
	ETerAttackType AttackType = ETerAttackType::Weak;

	/** Misses also return to the pool after this duration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield Test|Projectile", meta=(ClampMin="0.1", Units="s"))
	float SphereLifetime = 5.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield Test|Appearance")
	TObjectPtr<UStaticMesh> SphereMesh;

	UFUNCTION(BlueprintCallable, Category="Shield Test")
	void StartFiring();
	UFUNCTION(BlueprintCallable, Category="Shield Test")
	void StopFiring();
	/** Returns actual launched count. Exhausted pool slots are skipped, never allocated. */
	UFUNCTION(BlueprintCallable, Category="Shield Test")
	int32 FireBurst();
	UFUNCTION(BlueprintPure, Category="Shield Test")
	int32 GetActiveSphereCount() const { return ActiveSphereCount; }
	UFUNCTION(BlueprintPure, Category="Shield Test")
	int32 GetPoolSize() const { return SphereComponents.Num(); }
	UFUNCTION(BlueprintPure, Category="Shield Test")
	int32 GetResolvedHitCount() const { return ResolvedHitCount; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UTerShieldLaunchPreviewComponent> LaunchPreview;
#endif
	static constexpr int32 PoolCapacity = 10;
	struct FShot
	{
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Age = 0.0f;
		float Radius = 0.0f;
		float Damage = 0.0f;
		float Lifetime = 0.0f;
		bool bActive = false;
	};
	void AutoFire();
	bool ResolveTarget();
	FVector GetTargetCenter() const;
	void ReturnToPool(int32 Index);

	UPROPERTY(VisibleAnywhere, Category="Shield Test")
	TObjectPtr<UArrowComponent> LaunchDirection;
	UPROPERTY(VisibleAnywhere, Category="Shield Test")
	TObjectPtr<UAbilitySystemComponent> SourceAbilitySystem;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SphereComponents;
	TWeakObjectPtr<AActor> ResolvedTarget;
	TWeakObjectPtr<UTerPlayerShieldVFXComponent> TargetShield;
	FShot Shots[PoolCapacity];
	FVector PreviousTargetCenter = FVector::ZeroVector;
	FTimerHandle FireTimer;
	int32 ActiveSphereCount = 0;
	int32 ResolvedHitCount = 0;
};
