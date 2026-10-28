#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerPlayerShieldVFXComponent.generated.h"

class UAbilitySystemComponent;
class UTerShieldHitVFXProfile;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class UNiagaraSystem;
class UTerDamageReceiverComponent;
struct FOnAttributeChangeData;
struct FTerGameplayEffectContext;
struct FTerCombatHitData;
struct FTerDamageResolution;

UENUM(BlueprintType)
enum class ETerShieldVisualEvent : uint8
{
	Impact,
	Break,
	Restore
};

USTRUCT()
struct FTerActiveShieldVisual
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Component;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;
	FVector Direction = FVector::ForwardVector;
	FVector Origin = FVector::ZeroVector;
	float Age = 0.0f;
	float Duration = 0.0f;
	float Radius = 130.0f;
	ETerShieldVisualEvent Event = ETerShieldVisualEvent::Impact;
};

/** Event-driven regenerative shield presentation. No persistent visible shell or collision changes. */
UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerShieldVFXComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPlayerShieldVFXComponent();
	void InitializeWithAbilitySystem(UAbilitySystemComponent* AbilitySystem);
	void UninitializeFromAbilitySystem();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield VFX")
	FVector CenterOffset = FVector::ZeroVector;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Assets")
	TSoftObjectPtr<UNiagaraSystem> ReactionSystem;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Assets")
	TSoftObjectPtr<UNiagaraSystem> ImpactSystem;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Assets")
	TSoftObjectPtr<UNiagaraSystem> RestoreSystem;

	/** Additional contact shockwave. Appearance and lifetime are authored in Niagara/materials. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Assets")
	TObjectPtr<UNiagaraSystem> ShockwaveSystem;

	FTransform GetImpactTransform(const FTerGameplayEffectContext& Context, const FTerCombatHitData& Hit) const;

	/** Impact presentation by attack tag / attack type (e.g. Hit_Radius scale). Empty keeps the authored MI values. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Assets")
	TObjectPtr<UTerShieldHitVFXProfile> HitProfile;

	/**
	 * On break, the shatter uses the normal impact Hit_Radius (impact MI x HitProfile scale),
	 * and the impact shell played with it uses that radius times this multiplier.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Hit", meta=(ClampMin="0.0"))
	float BreakImpactHitRadiusMultiplier = 1.3f;

	/** Manual visual preview only. Gameplay uses actual resolved shield damage and attribute changes. */
	UFUNCTION(BlueprintCallable, Category="Shield VFX|Preview")
	void PreviewShieldEffect(ETerShieldVisualEvent Event, FVector HitDirection,
		ETerAttackType AttackType = ETerAttackType::Weak, FGameplayTag AttackTag = FGameplayTag());
	UFUNCTION(BlueprintPure, Category="Shield VFX")
	int32 GetActiveShieldEffectCount() const { return ActiveVisuals.Num(); }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleCombatResolved(const FTerGameplayEffectContext& Context, const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution);
	void HandleArmorChanged(const FOnAttributeChangeData& Change);
	void SpawnVisual(ETerShieldVisualEvent Event, const FVector& Direction, ETerAttackType AttackType,
		const FGameplayTag& AttackTag, float ImpactHitRadiusMultiplier = 1.0f,
		const FVector& IncomingDirection = FVector::ZeroVector, float DurationOverride = 0.0f);
	/** Normal impact Hit_Radius for this attack: impact MI value x HitProfile scale. */
	bool GetImpactHitRadius(const FGameplayTag& AttackTag, ETerAttackType AttackType, float& OutHitRadius) const;
	void UpdateVisual(FTerActiveShieldVisual& Visual);
	void ReleaseVisual(int32 Index);
	FVector GetShieldCenter() const;
	FVector GetImpactDirection(const FTerGameplayEffectContext& Context, const FTerCombatHitData& Hit) const;
	float CachedShieldRadius = 130.0f;
	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	TWeakObjectPtr<UTerDamageReceiverComponent> Receiver;
	FDelegateHandle ArmorChangedHandle;
	FDelegateHandle CombatResolvedHandle;
	bool bAwaitingFullRestore = false;
	UPROPERTY(Transient)
	TArray<FTerActiveShieldVisual> ActiveVisuals;
	// Retain up to six inactive component/MID pairs across hit, break and restore.
	UPROPERTY(Transient)
	TArray<FTerActiveShieldVisual> InactiveVisuals;
};
