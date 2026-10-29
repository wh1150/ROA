#pragma once

#include "Components/ActorComponent.h"
#include "Engine/HitResult.h"
#include "TerDamageVFXComponent.generated.h"

class UTerDamageVFXProfile;
class USkeletalMeshComponent;
class UNiagaraComponent;

USTRUCT(BlueprintType)
struct FTerDamageVFXState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 SiteIndex = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly) int32 StageIndex = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly) bool bOwnerDead = false;
};

USTRUCT()
struct FTerDamageVFXPresentation
{
	GENERATED_BODY()
	UPROPERTY() int32 SiteIndex = INDEX_NONE;
	UPROPERTY() int32 StageIndex = INDEX_NONE;
	UPROPERTY(Transient) TArray<TObjectPtr<UNiagaraComponent>> Effects;
};

/** Event-driven damage presentation; no per-frame health polling or asset loading. */
UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerDamageVFXComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UTerDamageVFXComponent();
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Damage VFX")
	TObjectPtr<UTerDamageVFXProfile> Profile;

	void Initialize(USkeletalMeshComponent* InMesh);
	/** Call on authority AFTER damage is resolved, with this hit's context (not a cached previous hit). */
	void ProcessHealthDamage(float HealthBefore, float HealthAfter, float MaxHealth, const FHitResult* Hit);
	/** Explicit encounter reset; ordinary healing does not repair visible damage. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Damage VFX") void ResetDamageVFX();
	UFUNCTION(BlueprintPure, Category="Damage VFX") TArray<FTerDamageVFXState> GetDamageVFXStates() const { return States; }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION() void OnRep_States();
	void RefreshPresentation();
	void ClearPresentation(bool bImmediate);
	int32 FindSite(const FHitResult* Hit, int32 StageIndex, bool bSpreadToUnusedSites = false) const;
	UPROPERTY(ReplicatedUsing=OnRep_States) TArray<FTerDamageVFXState> States;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(Transient) TArray<FTerDamageVFXPresentation> Presentation;
	TSet<int32> ConsumedStages;
};
