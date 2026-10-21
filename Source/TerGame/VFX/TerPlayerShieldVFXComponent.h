#pragma once

#include "Components/ActorComponent.h"
#include "TerPlayerShieldVFXComponent.generated.h"

class UAbilitySystemComponent;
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

	/** Manual visual preview only. Gameplay uses actual resolved shield damage and attribute changes. */
	UFUNCTION(BlueprintCallable, Category="Shield VFX|Preview")
	void PreviewShieldEffect(ETerShieldVisualEvent Event, FVector HitDirection);
	UFUNCTION(BlueprintPure, Category="Shield VFX")
	int32 GetActiveShieldEffectCount() const { return ActiveVisuals.Num(); }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleCombatResolved(const FTerGameplayEffectContext& Context, const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution);
	void HandleArmorChanged(const FOnAttributeChangeData& Change);
	void SpawnVisual(ETerShieldVisualEvent Event, const FVector& Direction);
	void UpdateVisual(FTerActiveShieldVisual& Visual);
	void ReleaseVisual(int32 Index);
	FVector GetShieldCenter() const;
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
