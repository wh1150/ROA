#pragma once

#include "Combat/Damage/TerDamageTypes.h"
#include "Components/ActorComponent.h"
#include "TerDamageReceiverComponent.generated.h"

class UAbilitySystemComponent;
class UBossArmorComponent;
class UTerCharacterAttributeSet;
class UTerCombatComponent;
class UTerPoiseComponent;
struct FGameplayEffectSpec;
struct FTerCombatHitData;
struct FTerGameplayEffectContext;

/** Receives and resolves incoming combat damage. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerDamageReceiverComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerDamageReceiverComponent();

	void InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent);
	void UninitializeFromAbilitySystem();

	/** Executes and resolves recognized combat-hit specs on authority. */
	bool ReceiveCombatHit(const FTerCombatHitRequest& Request);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Damage", meta=(ClampMin="0.0", ClampMax="1.0"))
	float UnguardedArmorDamageRatio = 0.7f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Damage", meta=(ClampMin="0.0", ClampMax="1.0"))
	float GuardedDamageRatio = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Damage", meta=(ClampMin="0.0"))
	float PerfectGuardPoiseDamage = 30.0f;

private:
	struct FPendingDamageExecution
	{
		FGameplayEffectContextHandle EffectContext;
		float IncomingDamage = 0.0f;
		bool bExecuted = false;
	};

	bool ResolveCombatHit(
		const FTerCombatHitRequest& Request,
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		float IncomingDamage);
	void HandleIncomingDamageExecuted(const FGameplayEffectSpec& DamageSpec, float IncomingDamage);
	const FTerGameplayEffectContext* GetGameplayEffectContext(const FTerCombatHitRequest& Request) const;
	bool IsSourceInGuardArc(const FTerGameplayEffectContext& EffectContext) const;
	void ApplyResolvedAttributeDamage(
		float HealthDamage,
		float RegenerativeArmorDamage,
		FTerDamageResolution& OutResolution) const;
	bool ApplyMonsterArmorDamage(const FGameplayEffectSpecHandle& ArmorDamageSpec) const;
	void ApplyPerfectGuardCounter(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData) const;

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;
	TWeakObjectPtr<UTerCharacterAttributeSet> CharacterAttributes;
	TWeakObjectPtr<UTerPoiseComponent> PoiseComponent;
	TWeakObjectPtr<UTerCombatComponent> CombatComponent;
	TWeakObjectPtr<UBossArmorComponent> MonsterArmorComponent;
	FDelegateHandle IncomingDamageDelegateHandle;
	TArray<FPendingDamageExecution*> PendingDamageExecutions;
};
