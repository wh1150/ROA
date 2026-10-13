#pragma once

#include "Combat/Damage/TerDamageTypes.h"
#include "Components/ActorComponent.h"
#include "Curves/CurveFloat.h"
#include "GameplayTagContainer.h"
#include "Misc/Guid.h"
#include "TerCombatComponent.generated.h"

class UAbilitySystemComponent;
class UAnimInstance;
class UAnimMontage;
class UTerPoiseComponent;
class AActor;
struct FTerCombatHitData;
struct FTerGameplayEffectContext;

UENUM(BlueprintType)
enum class ETerCombatReaction : uint8
{
	None,
	GuardBroken,
	/** Poise break sizes, chosen by how far Poise would have dropped below zero. */
	PoiseBrokenSmall,
	ArmorDepleted,
	Death,
	/** Guard reactions keep the guard ability running. GuardHit adds guard stun while it plays. */
	GuardHit,
	PerfectGuard,
	/** Larger Poise break sizes. A size without montages falls back to the next smaller one. */
	PoiseBrokenMiddle,
	PoiseBrokenLarge
};

/** Directional animation choices for one reaction. Direction names describe where the attacker is relative to the target. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCombatReactionMontages
{
	GENERATED_BODY()

	UAnimMontage* Resolve(const AActor* Target, const FVector& AttackDirection) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	TObjectPtr<UAnimMontage> Fallback;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	TObjectPtr<UAnimMontage> Front;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	TObjectPtr<UAnimMontage> Back;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	TObjectPtr<UAnimMontage> Left;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	TObjectPtr<UAnimMontage> Right;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FTerCombatReactionDelegate,
	ETerCombatReaction, Reaction,
	FVector, AttackDirection);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FTerCombatReactionFinishedDelegate,
	ETerCombatReaction, Reaction);

/** Coordinates combat reactions, action cancellation, state tags, and player regenerative-armor recovery. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerCombatComponent();

	void InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent);
	void UninitializeFromAbilitySystem();
	void HandleDamageResolved(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		const FTerDamageResolution& Resolution);

	/** Replaces the ReactionMontages entry for one reaction, such as the player's weapon guard motions. Null clears it. */
	void SetReactionMontageOverride(ETerCombatReaction Reaction, UAnimMontage* Montage);
	void ClearReactionMontageOverrides();

	/** Holds StateTag while at least one window is open. Reactions and death close every window. */
	FGuid AddStateWindow(FGameplayTag StateTag);
	void RemoveStateWindow(const FGuid& Handle);
	/** Closes the windows holding StateTag, or every window when StateTag is invalid. */
	void ClearStateWindows(FGameplayTag StateTag = FGameplayTag());

	void BeginDodgeInvulnerability(float DashDuration, float StartRatio, float EndRatio);
	void EndDodgeInvulnerability();
	bool IsDodgeInvulnerable() const;

	/** Stops a Perfect Guard or GuardHit reaction early, for example when the guard is released. */
	void StopGuardReaction();

	float GetGuardImpactPoiseDamage() const { return GuardImpactPoiseDamage; }
	void SetGuardReactionPlayRate(float PlayRate);

	/** Disable when another system finishes reactions that have no montage, such as the boss stagger ability. */
	void SetFinishReactionWithoutMontage(bool bEnabled) { bFinishReactionWithoutMontage = bEnabled; }

	UFUNCTION(BlueprintCallable, Category="Ter|Combat")
	void FinishReaction();

	/** Guard may interrupt only small and middle Poise reactions. */
	bool CanEnterGuard() const;
	bool TryInterruptReactionForGuard();

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsReacting() const { return ActiveReaction != ETerCombatReaction::None; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	ETerCombatReaction GetActiveReaction() const { return ActiveReaction; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsPlayingReactionAnimation() const { return ActiveReactionMontage != nullptr; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	ETerCombatReaction GetActiveGuardReaction() const { return ActiveGuardReaction; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsStaggered() const { return IsStaggerReaction(ActiveReaction); }

	/** Guard break, every Poise break size, and armor depletion interrupt the owner. */
	static bool IsStaggerReaction(ETerCombatReaction Reaction);

	UPROPERTY(BlueprintAssignable, Category="Ter|Combat")
	FTerCombatReactionDelegate OnReactionRequested;

	UPROPERTY(BlueprintAssignable, Category="Ter|Combat")
	FTerCombatReactionFinishedDelegate OnReactionFinished;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Real-time hit stop for both participants after an unguarded damaging hit. Zero disables it. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Hit Stop", meta=(ClampMin="0.0", Units="s"))
	float HitStopDuration = 0.05f;

	/** Real-time duration. Zero disables Perfect Guard slow motion. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Perfect Guard Slow Motion", meta=(ClampMin="0.0", Units="s"))
	float PerfectGuardSlowMotionDuration = 0.35f;

	/** X: normalized progress (0-1). Y: multiplier of the original world dilation (clamped to 0.01-1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Perfect Guard Slow Motion")
	FRuntimeFloatCurve PerfectGuardSlowMotionCurve;

	/** Real-time duration. Zero disables successful dodge slow motion. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Dodge Slow Motion", meta=(ClampMin="0.0", Units="s"))
	float DodgeSlowMotionDuration = 0.35f;

	/** X: normalized progress (0-1). Y: multiplier of the original world dilation (clamped to 0.01-1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Dodge Slow Motion")
	FRuntimeFloatCurve DodgeSlowMotionCurve;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float ArmorRecoveryDelay = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float ArmorRecoveryRatePerSecond = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.01"))
	float ArmorRecoveryTickInterval = 0.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float BrokenArmorRecoveryDelay = 5.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0", ClampMax="1.0"))
	float BrokenArmorRecoveryRatio = 0.25f;

	/** Optional per-reaction animations. A directional entry falls back to Fallback when it is unset. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	TMap<ETerCombatReaction, FTerCombatReactionMontages> ReactionMontages;

	/** Finishes a stagger reaction at once when no reaction montage plays, instead of leaving it active. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Reaction")
	bool bFinishReactionWithoutMontage = true;

	/** Poise overflow at or above this plays PoiseBrokenMiddle. Below it plays PoiseBrokenSmall. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Reaction", meta=(ClampMin="0.0"))
	float PoiseBreakMiddleOverflow = 30.0f;

	/** Poise overflow at or above this plays PoiseBrokenLarge. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Reaction", meta=(ClampMin="0.0"))
	float PoiseBreakLargeOverflow = 75.0f;

private:
	void OpenDodgeInvulnerabilityWindow();

	void BeginReaction(ETerCombatReaction Reaction, const FVector& AttackDirection);
	ETerCombatReaction ResolvePoiseBreakReaction(float PoiseBreakOverflow) const;
	void BeginGuardReaction(ETerCombatReaction Reaction, const FVector& AttackDirection, float IncomingPoiseDamage);
	void FinishGuardReaction();
	void ClearGuardReaction();
	void BroadcastDefenseMessage(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		ETerDamageDefenseResult DefenseResult);
	void RefreshStateWindowTag(const FGameplayTag& StateTag);
	void EnterDeath(const FVector& AttackDirection);
	bool PlayReactionAnimation(ETerCombatReaction Reaction, const FVector& AttackDirection);
	void StopReactionAnimation();

	UFUNCTION()
	void HandleReactionMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	void ScheduleArmorRecovery();
	void BeginArmorRecovery();
	void RecoverArmorTick();
	void RecoverBrokenArmor();
	void ClearArmorRecoveryTimers();
	void ClearOwnedStateTags();

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;
	TWeakObjectPtr<UTerPoiseComponent> PoiseComponent;
	TWeakObjectPtr<UAnimInstance> ReactionAnimInstance;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveReactionMontage;
	UPROPERTY(Transient)
	TMap<ETerCombatReaction, TObjectPtr<UAnimMontage>> ReactionMontageOverrides;
	TMap<FGuid, FGameplayTag> StateWindows;
	ETerCombatReaction ActiveReaction = ETerCombatReaction::None;
	ETerCombatReaction ActiveGuardReaction = ETerCombatReaction::None;
	float GuardImpactPoiseDamage = 0.0f;
	bool bDead = false;
	bool bRegenerativeArmorBroken = false;
	bool bDodgeSucceeded = false;
	FGuid DodgeInvulnerabilityHandle;
	double DodgeInvulnerabilityEndTime = 0.0;
	FTimerHandle DodgeInvulnerabilityTimerHandle;
	FTimerHandle ArmorRecoveryDelayTimerHandle;
	FTimerHandle ArmorRecoveryTickTimerHandle;
	FTimerHandle BrokenArmorRecoveryTimerHandle;
};
