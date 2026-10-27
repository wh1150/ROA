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
class UMaterialInterface;
class UCurveFloat;
class UTerCameraModifier_ShieldTransition;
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

	/** Impact presentation by attack tag / attack type (e.g. Hit_Radius scale). Empty keeps the authored MI values. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Assets")
	TObjectPtr<UTerShieldHitVFXProfile> HitProfile;

	/**
	 * On break, the shatter uses the normal impact Hit_Radius (impact MI x HitProfile scale),
	 * and the impact shell played with it uses that radius times this multiplier.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Hit", meta=(ClampMin="0.0"))
	float BreakImpactHitRadiusMultiplier = 1.3f;

	// --- 생성 완료·파괴 시 소유 플레이어 카메라에 적용할 포스트 프로세스 MI. 비우면 생략한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition")
	TObjectPtr<UMaterialInterface> TransitionMaterial;

	// --- 재생 쉴드가 최대치에 도달한 뒤 중앙에서 가장자리까지 채우는 시간(초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Restore", meta=(ClampMin="0.001"))
	float RestoreTransitionDuration = 0.5f;

	// --- 생성 진행 커브. X=정규화 시간 0~1, Y=진행률 0~1. (0,0)~(1,1)로 작성하며 비우면 선형이다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Restore")
	TObjectPtr<UCurveFloat> RestoreProgressCurve;

	// --- 완전 파괴 시 가장자리에서 중앙으로 되감는 시간(초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Break", meta=(ClampMin="0.001"))
	float BreakTransitionDuration = 0.35f;

	// --- 파괴 진행 커브. X=정규화 시간 0~1, Y=진행률 0~1. (0,0)~(1,1)로 작성하며 비우면 선형이다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Break")
	TObjectPtr<UCurveFloat> BreakProgressCurve;

	// --- 생성 진행 완료 후 왜곡·색상이 사라지는 시간(초). 기존 BP 저장값을 유지한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Restore",
		meta=(ClampMin="0.001", DisplayName="Restore Fade Out Duration"))
	float TransitionFadeOutDuration = 0.25f;

	// --- 파괴 진행 완료 후 왜곡·색상이 사라지는 시간(초). 생성 페이드와 독립적으로 조절한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Break", meta=(ClampMin="0.001"))
	float BreakFadeOutDuration = 0.25f;

	/** Manual visual preview only. Gameplay uses actual resolved shield damage and attribute changes. */
	UFUNCTION(BlueprintCallable, Category="Shield VFX|Preview")
	void PreviewShieldEffect(ETerShieldVisualEvent Event, FVector HitDirection,
		ETerAttackType AttackType = ETerAttackType::Weak, FGameplayTag AttackTag = FGameplayTag());
	UFUNCTION(BlueprintPure, Category="Shield VFX")
	int32 GetActiveShieldEffectCount() const { return ActiveVisuals.Num(); }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void PlayTransition(ETerShieldVisualEvent Event);
	TWeakObjectPtr<UTerCameraModifier_ShieldTransition> TransitionModifier;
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
	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	TWeakObjectPtr<UTerDamageReceiverComponent> Receiver;
	FDelegateHandle ArmorChangedHandle;
	FDelegateHandle CombatResolvedHandle;
	bool bAwaitingRestore = false;
	UPROPERTY(Transient)
	TArray<FTerActiveShieldVisual> ActiveVisuals;
	// Retain up to six inactive component/MID pairs across hit, break and restore.
	UPROPERTY(Transient)
	TArray<FTerActiveShieldVisual> InactiveVisuals;
};
