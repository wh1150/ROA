#pragma once

#include "Components/ActorComponent.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Engine/TimerHandle.h"
#include "Engine/EngineTypes.h"
#include "TerArmorVFXComponent.generated.h"

class UAnimMontage;
class UBossArmorComponent;
class UNiagaraComponent;
class USkeletalMeshComponent;
class UTerArmorVFXProfile;
class UTerArmorPresentationSubsystem;
class UPrimitiveComponent;
class USceneComponent;
struct FTerArmorVFXAttachment;
struct FTerArmorVFXEffect;
struct FTerArmorVFXPart;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerArmorDeathPresentationFinishedDelegate, AActor*, DeadActor);

USTRUCT()
struct FTerArmorVFXRuntimePart
{
	GENERATED_BODY()

	bool bHasArmorState = false;
	bool bBroken = false;
	bool bDamageShown = false;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Smoke;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Sparks;
	TArray<TWeakObjectPtr<USkeletalMeshComponent>> Visuals;
};

/** Armor events drive presentation without Tick; death uses bounded one-shot timers. */
UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerArmorVFXComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerArmorVFXComponent();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Armor VFX")
	TObjectPtr<UTerArmorVFXProfile> Profile;

	/** Test presentation only; does not change armor health or trigger a break burst. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Armor VFX|Test")
	bool bShowDamageWhileIntact = false;

	/** Fires when the corpse has dissolved. A bound listener owns the actor's lifetime; unbound, the actor is destroyed. */
	UPROPERTY(BlueprintAssignable, Category="Armor VFX|Death")
	FTerArmorDeathPresentationFinishedDelegate OnDeathPresentationFinished;

	UFUNCTION(BlueprintCallable, Category="Armor VFX|Test")
	void SetShowDamageWhileIntact(bool bShow);

	/** Construction Script bridge for existing editor-only break-preview markers. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Armor VFX")
	void RefreshEditorPreview();

	/** Called by the montage notify; repeated calls and stale notifies have no effect. */
	UFUNCTION(BlueprintCallable, Category="Armor VFX|Death")
	void TriggerDeathExplosion();

	/** Small blast on one bone while malfunctioning; ignored outside the malfunction phase. */
	UFUNCTION(BlueprintCallable, Category="Armor VFX|Death")
	void TriggerDeathPop(FName Socket, float Scale);

	/** Presentation reset only. Gameplay health/combat reset remains the spawn system's responsibility. */
	UFUNCTION(BlueprintCallable, Category="Armor VFX")
	void ResetPresentationForReuse();

	void SetDamageBudgetGranted(bool bGranted);
	bool IsDamageBudgetGranted() const { return bDamageBudgetGranted; }

	/** True between the explosion and the start of the dissolve. */
	bool IsCorpseHolding() const { return DeathPhase == EDeathPhase::Exploded; }
	/** Skips the remaining corpse hold and starts the dissolve now. */
	void ExpireCorpse();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION() void HandleArmorChanged(FName EntryId, float CurrentArmor, float MaxArmor);
	UFUNCTION() void HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);
	/** Combat clears reaction overrides on every ability system initialization, so this runs after each one. */
	void ApplyDeathMontageOverride();
	void UpdatePart(int32 Index, bool bBroken, bool bAllowBreakBurst);
	void UpdateVisuals(int32 Index, bool bBroken, bool bSpawnPieces);
	void RefreshDamageRegistration();
	void BeginDissolve();
	void SettleRemains();
	void FinishDeath();
	void CachePresentationMeshes();
	void ReleaseDamageComponent(TObjectPtr<UNiagaraComponent>& Component, bool bImmediate);
	void SetDamageShown(int32 Index, bool bShow);
	UNiagaraComponent* SpawnAttached(const FTerArmorVFXEffect& Effect, const FTerArmorVFXAttachment& Attachment);
	void SpawnBreak(const FTerArmorVFXPart& Part);
	USkeletalMeshComponent* ResolveMesh() const;
	UTerArmorPresentationSubsystem* Budget() const;
	enum class EDeathPhase : uint8 { Alive, Malfunction, Exploded, Dissolving };
	EDeathPhase DeathPhase = EDeathPhase::Alive;
	bool bDeathDamage = false;
	/** Kept remains stop smoking once the corpse has settled. */
	bool bRemainsSettled = false;
	bool bDamageBudgetGranted = false;
	bool bInitialActorCollision = true;
	bool bInitialBlendPhysics = false;
	FTimerHandle DeathWatchdog;
	FTimerHandle DissolveTimer;
	FTimerHandle CleanupTimer;
	FDelegateHandle CombatInitializedHandle;
	/** Every owned primitive, so death can switch off all collision but ragdoll/weapons and reuse can restore it. */
	struct FInitialPrimitiveState
	{
		TWeakObjectPtr<UPrimitiveComponent> Component;
		TWeakObjectPtr<USceneComponent> Parent;
		FName Socket;
		FTransform RelativeTransform;
		FName CollisionProfile;
		FCollisionResponseContainer Responses;
		ECollisionEnabled::Type Collision = ECollisionEnabled::NoCollision;
		ECollisionChannel ObjectType = ECC_WorldDynamic;
	};
	TArray<FInitialPrimitiveState> InitialPrimitives;
	TArray<TWeakObjectPtr<USkeletalMeshComponent>> DissolveMeshes;

	UPROPERTY(Transient) TObjectPtr<UBossArmorComponent> Armor;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UTerCombatComponent> Combat;
	/** Picked once per spawn from the profile's death montages. */
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> DeathMontage;
	UPROPERTY(Transient) TArray<FTerArmorVFXRuntimePart> RuntimeParts;
};
