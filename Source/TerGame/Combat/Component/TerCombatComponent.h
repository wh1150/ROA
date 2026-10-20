#pragma once

#include "Combat/Data/TerCombatReactionTypes.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "GameplayTagContainer.h"
#include "Misc/Guid.h"
#include "TerCombatComponent.generated.h"

class UAbilitySystemComponent;
class UAnimInstance;
class UAnimMontage;
class UTerPoiseComponent;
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
	PoiseBrokenLarge,
	/** For enemy */
	HitWeak,
	HitStrong,
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FTerCombatReactionDelegate,
	ETerCombatReaction, Reaction,
	FVector, AttackDirection);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FTerCombatReactionFinishedDelegate,
	ETerCombatReaction, Reaction);

/** Coordinates shared combat reactions, action cancellation, state tags, and hit stop. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerCombatComponent();

	void InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent);
	virtual void UninitializeFromAbilitySystem();
	virtual void HandleDamageResolved(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		const FTerDamageResolution& Resolution);

	/** Replaces the ReactionMontages entry for one reaction, such as the player's weapon guard motions. Null clears it. */
	void SetReactionMontageOverride(ETerCombatReaction Reaction, UAnimMontage* Montage);
	void ClearReactionMontageOverrides();
	/** Play a short companion bump reaction without changing Health, armor, or Poise. */
	bool PlayHarmlessStagger(const FVector& AttackDirection, float Duration);
	bool IsHarmlessStaggerActive() const;

	/** Holds StateTag while at least one window is open. Reactions and death close every window. */
	FGuid AddStateWindow(FGameplayTag StateTag);
	void RemoveStateWindow(const FGuid& Handle);
	/** Closes the windows holding StateTag, or every window when StateTag is invalid. */
	void ClearStateWindows(FGameplayTag StateTag = FGameplayTag());

	/** Stops a Perfect Guard or GuardHit reaction early, for example when the guard is released. */
	void StopGuardReaction();

	float GetGuardImpactPoiseDamage() const { return GuardImpactPoiseDamage; }
	void SetGuardReactionPlayRate(float PlayRate);

	/** Disable when another system finishes reactions that have no montage, such as the boss stagger ability. */
	void SetFinishReactionWithoutMontage(bool bEnabled) { bFinishReactionWithoutMontage = bEnabled; }

	UFUNCTION(BlueprintCallable, Category="Ter|Combat")
	void FinishReaction();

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
	UAbilitySystemComponent* GetInitializedAbilitySystem() const { return AbilitySystemComponent.Get(); }
	bool HasStateWindow(const FGuid& Handle) const { return StateWindows.Contains(Handle); }
	virtual void EnterDeath(const FVector& AttackDirection);
	virtual void ClearOwnedStateTags();
	void BroadcastDefenseMessage(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		ETerDamageDefenseResult DefenseResult);

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Base real-time hit stop for both participants, scaled by applied poise damage and global settings. Zero disables it. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Hit Stop", meta=(ClampMin="0.0", Units="s"))
	float HitStopDuration = 0.05f;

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

	UPROPERTY(Transient)
	TMap<ETerCombatReaction, TObjectPtr<UAnimMontage>> ReactionMontageOverrides;
	
	virtual ETerCombatReaction ResolveHitReaction(const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) const;
	virtual UAnimMontage* ResolveReactionMontage(ETerCombatReaction Reaction, const FVector& AttackDirection) const;
	
	/** Shared reaction entry for specialized combat components. Keeps normal priority and cancellation rules. */
	bool BeginReaction(
		ETerCombatReaction Reaction,
		const FVector& AttackDirection,
		const FTerCombatReactionMontages* OneShotMontages = nullptr);

private:
	ETerCombatReaction ResolvePoiseBreakReaction(float PoiseBreakOverflow) const;
	void BeginGuardReaction(ETerCombatReaction Reaction, const FVector& AttackDirection, float IncomingPoiseDamage);
	void FinishGuardReaction();
	void ClearGuardReaction();
	void RefreshStateWindowTag(const FGameplayTag& StateTag);
	bool PlayReactionAnimation(
		ETerCombatReaction Reaction,
		const FVector& AttackDirection,
		const FTerCombatReactionMontages* OneShotMontages = nullptr);
	void StopReactionAnimation();

	void HandleReactionMontageEnded(UAnimMontage* Montage, bool bInterrupted, uint64 AnimationSerial);

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;
	TWeakObjectPtr<UTerPoiseComponent> PoiseComponent;
	TWeakObjectPtr<UAnimInstance> ReactionAnimInstance;
	uint64 ReactionAnimationSerial = 0;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveReactionMontage;
	
	TMap<FGuid, FGameplayTag> StateWindows;
	ETerCombatReaction ActiveReaction = ETerCombatReaction::None;
	ETerCombatReaction ActiveGuardReaction = ETerCombatReaction::None;
	float GuardImpactPoiseDamage = 0.0f;
	bool bDead = false;
	FTimerHandle HarmlessStaggerTimerHandle;
};
