#pragma once

#include "Components/ActorComponent.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Engine/TimerHandle.h"
#include "Engine/EngineTypes.h"
#include "TerArmorVFXComponent.generated.h"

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

	UFUNCTION(BlueprintCallable, Category="Armor VFX|Test")
	void SetShowDamageWhileIntact(bool bShow);

	/** Construction Script bridge for existing editor-only break-preview markers. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Armor VFX")
	void RefreshEditorPreview();

	/** Called by the montage notify; repeated calls and stale notifies have no effect. */
	UFUNCTION(BlueprintCallable, Category="Armor VFX|Death")
	void TriggerDeathExplosion();

	/** Presentation reset only. Gameplay health/combat reset remains the spawn system's responsibility. */
	UFUNCTION(BlueprintCallable, Category="Armor VFX")
	void ResetPresentationForReuse();

	void SetDamageBudgetGranted(bool bGranted);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION() void HandleArmorChanged(FName EntryId, float CurrentArmor, float MaxArmor);
	UFUNCTION() void HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);
	void UpdatePart(int32 Index, bool bBroken, bool bAllowBreakBurst);
	void UpdateVisuals(int32 Index, bool bBroken, bool bSpawnPieces);
	void RefreshDamageRegistration();
	void BeginDissolve();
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
	bool bDamageBudgetGranted = false;
	bool bInitialActorCollision = true;
	bool bInitialBlendPhysics = false;
	FTimerHandle DeathWatchdog;
	FTimerHandle DissolveTimer;
	FTimerHandle CleanupTimer;
	struct FInitialPrimitiveState
	{
		TWeakObjectPtr<UPrimitiveComponent> Component;
		TWeakObjectPtr<USceneComponent> Parent;
		FName Socket;
		FTransform RelativeTransform;
		FName CollisionProfile;
		FCollisionResponseContainer Responses;
		ECollisionEnabled::Type Collision = ECollisionEnabled::NoCollision;
	};
	TArray<FInitialPrimitiveState> InitialPrimitives;
	TArray<TWeakObjectPtr<USkeletalMeshComponent>> DissolveMeshes;

	UPROPERTY(Transient) TObjectPtr<UBossArmorComponent> Armor;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UTerCombatComponent> Combat;
	UPROPERTY(Transient) TArray<FTerArmorVFXRuntimePart> RuntimeParts;
};
