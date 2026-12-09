#pragma once

#include "Components/ActorComponent.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Engine/TimerHandle.h"
#include "Engine/EngineTypes.h"
#include "PhysicsEngine/ConstraintDrives.h"
#include "TerArmorVFXComponent.generated.h"

class UAbilitySystemComponent;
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
struct FOnAttributeChangeData;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerArmorDeathPresentationFinishedDelegate, AActor*, DeadActor);
DECLARE_MULTICAST_DELEGATE_OneParam(FTerArmorDeathAbsorptionDelegate, FVector);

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
	FTimerHandle TwitchTimer;
	double TwitchStart = -1.0;
	float TwitchSeed = 0.0f;
};

/** One running twitch, copied to the anim graph on the game thread. Times are world seconds. */
struct FTerMalfunctionTwitch
{
	FName Bone;
	double Start = 0.0;
	float Duration = 0.0f;
	float Frequency = 0.0f;
	float Angle = 0.0f;
	float Seed = 0.0f;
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

	/** One-shot NUX cue shortly before the body explodes or starts toppling. */
	FTerArmorDeathAbsorptionDelegate OnDeathAbsorption;
	bool IsWaitingForDeathAbsorption() const { return DeathPhase == EDeathPhase::Malfunction && !bDeathAbsorptionStarted; }

	/** Small blast on one bone while malfunctioning; ignored outside the malfunction phase. */
	UFUNCTION(BlueprintCallable, Category="Armor VFX|Death")
	void TriggerDeathPop(FName Socket, float Scale);

	/** Presentation reset only. Gameplay health/combat reset remains the spawn system's responsibility. */
	UFUNCTION(BlueprintCallable, Category="Armor VFX")
	void ResetPresentationForReuse();

	void SetDamageBudgetGranted(bool bGranted);
	bool IsDamageBudgetGranted() const { return bDamageBudgetGranted; }

	/** Appends twitches still running at Now (world seconds). Game thread only. */
	void GetActiveTwitches(double Now, TArray<FTerMalfunctionTwitch>& Out) const;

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
	/** Coalesced to the next tick so spawn-time MaxHealth/Health initialization never flashes smoke. */
	void HandleHealthChanged(const FOnAttributeChangeData& Data);
	void RefreshHealthParts();
	void RefreshCriticalEmbers();
	/** Combat clears reaction overrides on every ability system initialization, so this runs after each one. */
	void ApplyDeathMontageOverride();
	void UpdatePart(int32 Index, bool bBroken, bool bAllowBreakBurst);
	void UpdateVisuals(int32 Index, bool bBroken, bool bSpawnPieces);
	void RefreshDamageRegistration();
	/** Drives every joint toward the current (final montage) pose instead of the physics asset's rest pose. */
	void HoldJointsInCurrentPose();
	void StartRigorTopple();
	void StartDeathAbsorption();
	/** Short looping timer until release: checks for landing and shakes the joints. */
	void UpdateRigor();
	/** Picks a new small random drive target per joint. */
	void VibrateRigorJoints();
	UFUNCTION() void HandleRigorHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		FVector NormalImpulse, const FHitResult& Hit);
	/** Landing (or the fall-time fallback): keep shaking for the settle time, then release. */
	void BeginRigorSettle();
	/** Stops the shaking and restores the asset's joint drives so the body goes limp around the death pose. */
	void ReleaseRigor();
	void BeginDissolve();
	void SettleRemains();
	void FinishDeath();
	void CachePresentationMeshes();
	void ReleaseDamageComponent(TObjectPtr<UNiagaraComponent>& Component, bool bImmediate);
	void SetDamageShown(int32 Index, bool bShow);
	void ScheduleTwitch(int32 Index);
	void TriggerTwitch(int32 Index);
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
	bool bCriticalHealth = false;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> CriticalEmbers;
	bool bInitialActorCollision = true;
	bool bInitialBlendPhysics = false;
	/** Attack direction of the killing blow; a rigor body topples along it. */
	FVector DeathDirection = FVector::ZeroVector;
	/** Asset angular drive of each joint held for a rigor fall, restored on release. */
	struct FRigorJoint
	{
		int32 Index = INDEX_NONE;
		FAngularDriveConstraint Drive;
	};
	TArray<FRigorJoint> RigorJoints;
	/** Bodies that start near the feet; their contacts do not count as landing. */
	TSet<FName> RigorSupportBones;
	/** The body that started highest; it stopping low means the body has landed even if no hit event arrives. */
	int32 RigorTopBody = INDEX_NONE;
	float RigorTopHeight = 0.0f;
	double RigorPivotZ = 0.0;
	double RigorStartTime = 0.0;
	FTimerHandle RigorReleaseTimer;
	FTimerHandle RigorVibrationTimer;
	/** Rolled from Death.RigorChance when the owner dies: rigor fall instead of the explosion. */
	bool bRigorDeath = false;
	bool bRigorActive = false;
	bool bRigorLanded = false;
	bool bRigorNotifyWasEnabled = false;
	FTimerHandle DeathWatchdog;
	FTimerHandle DeathAbsorptionTimer;
	bool bDeathAbsorptionStarted = false;
	FTimerHandle DissolveTimer;
	FTimerHandle CleanupTimer;
	FTimerHandle HealthRefreshTimer;
	FDelegateHandle CombatInitializedHandle;
	FDelegateHandle HealthChangedHandle;
	FDelegateHandle MaxHealthChangedHandle;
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
	/** Also observes health on armored walkers when critical embers are configured. */
	UPROPERTY(Transient) TObjectPtr<UAbilitySystemComponent> HealthSource;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UTerCombatComponent> Combat;
	/** Picked once per spawn from the profile's death montages. */
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> DeathMontage;
	UPROPERTY(Transient) TArray<FTerArmorVFXRuntimePart> RuntimeParts;
};
