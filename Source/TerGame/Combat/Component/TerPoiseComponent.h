#pragma once

#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "TerPoiseComponent.generated.h"

class UAbilitySystemComponent;
class APlayerController;
class UCanvas;

/** Opaque ownership token for one temporary attack hyper-armor contribution. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerHyperArmorHandle
{
	GENERATED_BODY()

	bool IsValid() const { return Id.IsValid(); }

private:
	UPROPERTY(Transient)
	FGuid Id;

	friend class UTerPoiseComponent;
};

/** Result of one accepted Poise damage spec. */
struct TERGAME_API FTerPoiseDamageResult
{
	float AppliedDamage = 0.0f;
	bool bBroken = false;
	/** On a break, how far Poise would have dropped below zero (mitigated damage minus Poise before the hit). */
	float BreakOverflow = 0.0f;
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
	FTerPoiseDamageResult ApplyPoiseDamage(
		const FGameplayEffectSpecHandle& PoiseDamageSpec,
		bool bHasArmor,
		float DamageMultiplier = 1.0f);

	/** Registers one independently removable animation/ability contribution. */
	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Poise")
	FTerHyperArmorHandle AddAttackHyperArmor(float Multiplier);

	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Poise")
	bool UpdateAttackHyperArmor(FTerHyperArmorHandle Handle, float Multiplier);

	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Poise")
	void RemoveAttackHyperArmor(FTerHyperArmorHandle Handle);

	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Poise")
	void ClearAttackHyperArmor();

	/** Compatibility slot for simple callers. Prefer the handle API for overlapping animation states. */
	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Poise", meta=(DeprecatedFunction, DeprecationMessage="Use Add/Update/RemoveAttackHyperArmor with a handle."))
	void SetAttackHyperArmorMultiplier(float InMultiplier);

	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Poise", meta=(DeprecatedFunction, DeprecationMessage="Use RemoveAttackHyperArmor with a handle."))
	void ResetAttackHyperArmorMultiplier();

	UFUNCTION(BlueprintPure, Category="Ter|Combat|Poise")
	float GetEffectiveHyperArmorMultiplier(bool bHasArmor) const;

	UFUNCTION(BlueprintPure, Category="Ter|Combat|Poise")
	bool IsReactionImmune() const;

	UFUNCTION(BlueprintSetter)
	void SetDrawDebugPoise(bool bEnabled);

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Called after a break is detected, before recovery reads MaxPoise. */
	virtual void OnPoiseBroken(UAbilitySystemComponent* AbilitySystem);

	/** Called before the initialized ASC reference is released, including ASC replacement. */
	virtual void OnAbilitySystemUninitializing(UAbilitySystemComponent* AbilitySystem);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Poise", meta=(ClampMin="0.0"))
	float RecoveryDelay = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Poise", meta=(ClampMin="0.0", ClampMax="1.0"))
	float BreakRecoveryRatio = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Poise", meta=(ClampMin="0.0"))
	float ReactionImmunityDuration = 0.7f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Poise", meta=(ClampMin="0.0", ClampMax="1.0"))
	float ArmorHyperArmorMultiplier = 0.8f;

	/** Shows a gauge and current/maximum Poise above the owner while debug drawing is available. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetDrawDebugPoise, Category="Ter|Combat|Poise|Debug")
	bool bDrawDebugPoise = false;

private:
	void RefreshDebugPoiseDisplay();
	void StopDebugPoiseDisplay();
	void DrawDebugPoise(UCanvas* Canvas, APlayerController* PlayerController);
	void ScheduleFullRecovery();
	void RestorePoiseToMaximum();
	void RestorePoiseByRatio(float Ratio);
	void EndReactionImmunity();
	UAbilitySystemComponent* GetInitializedAbilitySystem() const;

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;
	TMap<FGuid, float> AttackHyperArmorModifiers;
	FTerHyperArmorHandle CompatibilityHyperArmorHandle;
	bool bReactionImmune = false;
	FTimerHandle RecoveryTimerHandle;
	FTimerHandle ReactionImmunityTimerHandle;
	FDelegateHandle DebugPoiseDrawHandle;
};
