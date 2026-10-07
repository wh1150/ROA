#pragma once

#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "TerPoiseComponent.generated.h"

class UAbilitySystemComponent;

/** Result of one accepted Poise damage spec. */
struct TERGAME_API FTerPoiseDamageResult
{
	float AppliedDamage = 0.0f;
	bool bBroken = false;
};

/** Owns Poise mitigation, recovery timing, and post-break immunity. Numeric Poise lives in the AttributeSet. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPoiseComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPoiseComponent();

	void InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent);
	void UninitializeFromAbilitySystem();

	/** Applies a positive Ter.Combat.Data.PoiseDamage value after mitigation. Authority only. */
	FTerPoiseDamageResult ApplyPoiseDamage(const FGameplayEffectSpecHandle& PoiseDamageSpec, bool bHasArmor);

	/** Temporary attack-state multiplier. Lower values provide stronger hyper armor. */
	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Poise")
	void SetAttackHyperArmorMultiplier(float InMultiplier);

	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Poise")
	void ResetAttackHyperArmorMultiplier();

	UFUNCTION(BlueprintPure, Category="Ter|Combat|Poise")
	float GetEffectiveHyperArmorMultiplier(bool bHasArmor) const;

	UFUNCTION(BlueprintPure, Category="Ter|Combat|Poise")
	bool IsReactionImmune() const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Poise", meta=(ClampMin="0.0"))
	float RecoveryDelay = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Poise", meta=(ClampMin="0.0", ClampMax="1.0"))
	float BreakRecoveryRatio = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Poise", meta=(ClampMin="0.0"))
	float ReactionImmunityDuration = 0.7f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Poise", meta=(ClampMin="0.0", ClampMax="1.0"))
	float ArmorHyperArmorMultiplier = 0.8f;

private:
	void ScheduleFullRecovery();
	void RestorePoiseToMaximum();
	void RestorePoiseByRatio(float Ratio);
	void EndReactionImmunity();
	UAbilitySystemComponent* GetInitializedAbilitySystem() const;

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;
	float AttackHyperArmorMultiplier = 1.0f;
	bool bReactionImmune = false;
	FTimerHandle RecoveryTimerHandle;
	FTimerHandle ReactionImmunityTimerHandle;
};
