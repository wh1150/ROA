#pragma once

#include "Combat/Damage/TerDamageTypes.h"
#include "Components/ActorComponent.h"
#include "TerDamageReceiverComponent.generated.h"

class UAbilitySystemComponent;
class UTerCharacterAttributeSet;
class UTerCombatComponent;
class UTerHitEffectProfile;
class UTerPoiseComponent;
struct FGameplayEffectSpec;
struct FTerCombatHitData;
struct FTerGameplayEffectContext;

DECLARE_MULTICAST_DELEGATE_ThreeParams(FTerCombatResolvedDelegate,
	const FTerGameplayEffectContext&, const FTerCombatHitData&, const FTerDamageResolution&);

/** Executes the common GAS damage bridge and delegates target-specific resolution to subclasses. */
UCLASS(Abstract, ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerDamageReceiverComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerDamageReceiverComponent();

	/** 대상의 피격 VFX DA입니다. 공격의 EffectTag로 Effects를 선택하며 여러 몬스터가 공유할 수 있습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Hit Effects", meta=(DisplayName="Hit VFX Profile"))
	TObjectPtr<UTerHitEffectProfile> HitVFXProfile = nullptr;

	virtual void InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent);
	virtual void UninitializeFromAbilitySystem();

	/** Executes and resolves recognized combat-hit specs on authority. */
	bool ReceiveCombatHit(const FTerCombatHitRequest& Request);

	FTerCombatResolvedDelegate OnCombatResolved;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual bool ResolveCombatHit(
		const FTerCombatHitRequest& Request,
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		float IncomingDamage)
		PURE_VIRTUAL(UTerDamageReceiverComponent::ResolveCombatHit, return false;);

	UAbilitySystemComponent* GetInitializedAbilitySystem() const { return AbilitySystemComponent.Get(); }
	virtual bool ResolveArmorOnlyHit(const FTerCombatHitRequest& Request,
		const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData) { return false; }
	UTerPoiseComponent* GetPoiseComponent() const { return PoiseComponent.Get(); }
	bool IsHitInGuardArc(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& Hit, bool bUseAttackOrigin) const;
	virtual bool ResolveHitEffectTransform(const FTerGameplayEffectContext& Context,
		const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution, FTransform& OutTransform) const { return false; }
	void ApplyHealthDamage(float HealthDamage, FTerDamageResolution& OutResolution) const;
	void PlayHitVFX(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		const FTerDamageResolution& Resolution,
		const FTerCombatHitRequest* VFXRequest) const;
	/** Also used for armor depletion without a target reaction or gameplay events. */
	void NotifyAttackResolved(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		const FTerDamageResolution& Resolution) const;
	void NotifyCombatResolved(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		const FTerDamageResolution& Resolution,
		bool bSendPlayerGameplayEvents = true, const FTerCombatHitRequest* VFXRequest = nullptr) const;

private:
	struct FPendingDamageExecution
	{
		FGameplayEffectContextHandle EffectContext;
		float IncomingDamage = 0.0f;
		bool bExecuted = false;
	};

	void HandleIncomingDamageExecuted(const FGameplayEffectSpec& DamageSpec, float IncomingDamage);
	/** bArmorOnly requests have empty specs; ArmorHitContext is the final context candidate. */
	const FTerGameplayEffectContext* GetGameplayEffectContext(const FTerCombatHitRequest& Request) const;

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;
	TWeakObjectPtr<UTerCharacterAttributeSet> CharacterAttributes;
	TWeakObjectPtr<UTerPoiseComponent> PoiseComponent;
	TWeakObjectPtr<UTerCombatComponent> CombatComponent;
	FDelegateHandle IncomingDamageDelegateHandle;
	TArray<FPendingDamageExecution*> PendingDamageExecutions;
};
