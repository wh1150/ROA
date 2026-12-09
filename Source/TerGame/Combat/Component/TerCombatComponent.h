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
	None = 0,
	GuardBroken = 1,
	/** The attack-authored ReactionStage determines the size of a Poise break. */
	PoiseBroken = 2,
	ArmorDepleted = 3,
	Death = 4,
	GuardHit = 5,
	PerfectGuard = 6,
	// Assets serialize enum names; removed legacy reaction keys require reauthoring.
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerCombatReactionResult
{
	GENERATED_BODY()

	FTerCombatReactionResult() = default;
	FTerCombatReactionResult(ETerCombatReaction InReaction, FGameplayTag InStage = FGameplayTag())
		: Reaction(InReaction), ReactionStage(InReaction == ETerCombatReaction::PoiseBroken ? InStage : FGameplayTag()) {}

	UPROPERTY(BlueprintReadOnly, Category="Ter|Combat")
	ETerCombatReaction Reaction = ETerCombatReaction::None;

	/** Meaningful only for PoiseBroken. This is the requested stage, not a montage fallback. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|Combat")
	FGameplayTag ReactionStage;

	bool operator==(const FTerCombatReactionResult& Other) const
	{
		return Reaction == Other.Reaction && ReactionStage == Other.ReactionStage;
	}
	bool operator!=(const FTerCombatReactionResult& Other) const { return !(*this == Other); }
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FTerCombatReactionDelegate,
	FTerCombatReactionResult, Result,
	FVector, AttackDirection);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FTerCombatReactionFinishedDelegate,
	FTerCombatReactionResult, Result);

/** Coordinates shared combat reactions, action cancellation, state tags, and hit stop. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerCombatComponent();

	void InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent);
	virtual void UninitializeFromAbilitySystem();
	/** Receives the result of this avatar's outgoing attack. Base combat has no presentation. */
	virtual void HandleAttackResolved(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		const FTerDamageResolution& Resolution);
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

	/** CanMove notify on a guard reaction montage: finishes the guard reaction (input free) while the montage keeps playing. */
	void EnterGuardReactionCanMove();
	/** Blends out a montage left playing by EnterGuardReactionCanMove with its own blend-out settings. Returns true when one was stopped. */
	bool StopCanMoveReactionMontage();
	/** The montage still playing after EnterGuardReactionCanMove, or null. */
	UAnimMontage* GetActiveCanMoveReactionMontage() const;
	/** Ends Medium/Large/Falldown hit stun from the owning montage instance while its recovery keeps playing. */
	void EndHitReaction(int32 MontageInstanceId);
	/** Stops only the released hit recovery, including its remaining root motion. */
	void StopHitRecoveryMontage();
	/** True only while OnReactionRequested is broadcast for a guarded hit absorbed by an ongoing heavy guard. */
	bool IsAbsorbingGuardReaction() const { return bAbsorbingGuardReaction; }

	float GetGuardImpactPoiseDamage() const { return GuardImpactPoiseDamage; }
	/** Normalized attack ReactionStage of the latest guarded hit. */
	FGameplayTag GetGuardImpactReactionStage() const { return GuardImpactReactionStage; }
	/** Played instead of GuardHit when a normal guard blocks Falldown.GuardKnockback. */
	void SetHeavyGuardHitMontage(UAnimMontage* Montage) { HeavyGuardHitMontage = Montage; }
	void SetGuardReactionPlayRate(float PlayRate);

	/** Disable when another system finishes reactions that have no montage, such as the boss stagger ability. */
	void SetFinishReactionWithoutMontage(bool bEnabled) { bFinishReactionWithoutMontage = bEnabled; }

	UFUNCTION(BlueprintCallable, Category="Ter|Combat")
	void FinishReaction();

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsReacting() const { return ActiveReactionResult.Reaction != ETerCombatReaction::None; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	ETerCombatReaction GetActiveReaction() const { return ActiveReactionResult.Reaction; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	FTerCombatReactionResult GetActiveReactionResult() const { return ActiveReactionResult; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	FGameplayTag GetActiveReactionStage() const { return ActiveReactionResult.ReactionStage; }

	virtual bool CanCancelReactionWithDash() const;
	bool DoesReactionBlockJump() const;

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsPlayingReactionAnimation() const { return ActiveReactionMontage != nullptr; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	ETerCombatReaction GetActiveGuardReaction() const { return ActiveGuardReaction; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsStaggered() const { return IsStaggerReaction(ActiveReactionResult.Reaction); }

	/** Guard break, staged Poise breaks, and armor depletion interrupt the owner. */
	static bool IsStaggerReaction(ETerCombatReaction Reaction);

	UPROPERTY(BlueprintAssignable, Category="Ter|Combat")
	FTerCombatReactionDelegate OnReactionRequested;

	UPROPERTY(BlueprintAssignable, Category="Ter|Combat")
	FTerCombatReactionFinishedDelegate OnReactionFinished;

	/** Fires after each ability system (re)initialization. Reaction montage overrides are cleared before it, so providers re-register here. */
	FSimpleMulticastDelegate OnAbilitySystemInitialized;

	bool IsAbilitySystemInitialized() const { return GetInitializedAbilitySystem() != nullptr; }

protected:
	void StopReactionAnimation();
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

	/** Attack-stage presentation. Missing/unusable stages fall back down the central order. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Reaction", meta=(Categories="Ter.Combat.Reaction"))
	TMap<FGameplayTag, FTerCombatReactionMontages> ReactionStageMontages;

	UPROPERTY(Transient)
	TMap<ETerCombatReaction, TObjectPtr<UAnimMontage>> ReactionMontageOverrides;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> HeavyGuardHitMontage;
	
	virtual FTerCombatReactionResult ResolveHitReaction(const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) const;
	virtual UAnimMontage* ResolveReactionMontage(const FTerCombatReactionResult& Result, const FVector& AttackDirection) const;
	virtual bool PlayReactionAnimation(
		const FTerCombatReactionResult& Result,
		const FVector& AttackDirection,
		const FTerCombatReactionMontages* OneShotMontages = nullptr);
	
	/** Shared reaction entry for specialized combat components. Keeps normal priority and cancellation rules. */
	virtual bool BeginReaction(
		const FTerCombatReactionResult& Result,
		const FVector& AttackDirection,
		const FTerCombatReactionMontages* OneShotMontages = nullptr, 
		bool bRestartSameReaction = false);
	
	virtual void AppendReactionPreservedAbilityTags(const FTerCombatReactionResult& Result, FGameplayTagContainer& PreservedAbilities) const;

	/** Shared by state-specific receivers, including Walker armed/unarmed maps in R4b. */
	UAnimMontage* ResolveStageReactionMontage(
		const TMap<FGameplayTag, FTerCombatReactionMontages>& StageMontages,
		FGameplayTag ReactionStage, const FVector& AttackDirection) const;

private:
	/** bHeavyPerfectGuard: a perfect guard against a perfect-guard-only GuardKnockback hit uses the heavy guard motion. */
	void BeginGuardReaction(ETerCombatReaction Reaction, const FVector& AttackDirection, float IncomingPoiseDamage, FGameplayTag ReactionStage,
		bool bHeavyPerfectGuard = false);
	void FinishGuardReaction();
	void ClearGuardReaction();
	void RefreshStateWindowTag(const FGameplayTag& StateTag);

	void HandleReactionMontageEnded(UAnimMontage* Montage, bool bInterrupted, uint64 AnimationSerial);

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;
	TWeakObjectPtr<UTerPoiseComponent> PoiseComponent;
	TWeakObjectPtr<UAnimInstance> ReactionAnimInstance;
	int32 ReactionMontageInstanceId = INDEX_NONE;
	uint64 ReactionAnimationSerial = 0;
	TWeakObjectPtr<UAnimInstance> HitRecoveryAnimInstance;
	int32 HitRecoveryMontageInstanceId = INDEX_NONE;
	TWeakObjectPtr<UAnimInstance> CanMoveAnimInstance;
	TWeakObjectPtr<UAnimMontage> CanMoveMontage;
	bool bAbsorbingGuardReaction = false;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveReactionMontage;
	
	TMap<FGuid, FGameplayTag> StateWindows;
	FTerCombatReactionResult ActiveReactionResult;
	ETerCombatReaction ActiveGuardReaction = ETerCombatReaction::None;
	float GuardImpactPoiseDamage = 0.0f;
	FGameplayTag GuardImpactReactionStage;
	bool bDead = false;
	FTimerHandle HarmlessStaggerTimerHandle;
};
