#pragma once

#include "Combat/Component/TerCombatComponent.h"
#include "Curves/CurveFloat.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Engine/TimerHandle.h"
#include "TerPlayerCombatComponent.generated.h"

enum class ETerHUDNoiseEvent : uint8;
class ATerJustDodgeDetector;

enum class ETerPlayerRootMotionSuppression : uint8
{
	Charge,
	AttackMovement,
	JumpAttack,
	LandingSlide,
	Dash,
	GuardPushback,
	ChargePush
};

/** Player guard entry, dodge invulnerability, defensive slow motion, and regenerative armor recovery. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerCombatComponent : public UTerCombatComponent
{
	GENERATED_BODY()

public:
	UTerPlayerCombatComponent();

	virtual void UninitializeFromAbilitySystem() override;
	virtual void HandleDamageResolved(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		const FTerDamageResolution& Resolution) override;

	void BeginDodgeInvulnerability(float DashDuration, float StartRatio, float EndRatio);
	void EndDodgeInvulnerability();
	bool IsDodgeInvulnerable() const;
	bool TryConfirmJustDodge(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData);
	/** 기존 Heavy 피격에 해당하는 넘어짐 상태입니다. */
	bool IsHeavyReacting() const;
	bool DoesReactionBlockMovement() const;

	/** Clears only regenerative armor recovery state; death and other combat states are unchanged. */
	void ResetRegenerativeArmorRecovery();
	bool IsInitializedWithAbilitySystem(const UAbilitySystemComponent* AbilitySystem) const
	{
		return GetInitializedAbilitySystem() == AbilitySystem;
	}

	/** Guard cancellation follows the requested stage rules. */
	bool CanEnterGuard() const;
	bool TryInterruptReactionForGuard();

	void ApplyChargeHitFeedback(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution);
	void StopChargePush();
	/** 억제 상태가 모두 해제되면 몽타주 루트모션을 허용합니다. */
	void SetRootMotionSuppressed(ETerPlayerRootMotionSuppression Reason, bool bSuppressed);
	
#if !UE_BUILD_SHIPPING
	/** Pawn-local debug mode: 0 normal, 1 Health protection, 2 ignore incoming combat hits. */
	bool SetCheatMode(int32 Mode);
	int32 GetCheatMode() const { return CheatMode; }
	bool SetInfiniteShield(bool bEnabled);
	bool HasInfiniteShield() const { return bInfiniteShield; }
	bool CheatRequestReaction(const FTerCombatReactionResult& Result, const FVector& AttackDirection);
#endif

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EnterDeath(const FVector& AttackDirection) override;
	virtual void ClearOwnedStateTags() override;
	virtual bool BeginReaction(const FTerCombatReactionResult& Result, const FVector& AttackDirection,
		const FTerCombatReactionMontages* OneShotMontages = nullptr, bool bRestartSameReaction = false) override;
	virtual bool PlayReactionAnimation(
		const FTerCombatReactionResult& Result,
		const FVector& AttackDirection,
		const FTerCombatReactionMontages* OneShotMontages = nullptr) override;

	/** Real-time duration. Zero disables Perfect Guard slow motion. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Perfect Guard Slow Motion", meta=(ClampMin="0.0", Units="s"))
	float PerfectGuardSlowMotionDuration = 0.35f;

	/** X: normalized progress (0-1). Y: multiplier of the original world dilation (clamped to 0.01-1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Perfect Guard Slow Motion")
	FRuntimeFloatCurve PerfectGuardSlowMotionCurve;

	/** Initial real-time duration before the player returns to normal speed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Dodge Slow Motion", meta=(ClampMin="0.0", Units="s"))
	float DodgeSlowMotionDuration = 0.35f;

	/** With a reward, the initial Y value is held throughout. Otherwise X is normalized progress and Y is the world multiplier. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Dodge Slow Motion")
	FRuntimeFloatCurve DodgeSlowMotionCurve;

	/** Real-time reward after the initial dodge slow motion: the world stays slow while the player returns to normal speed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Dodge Slow Motion", meta=(ClampMin="0.0", Units="s"))
	float DodgeSlowMotionRewardDuration = 3.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float ArmorRecoveryDelay = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float ArmorRecoveryRatePerSecond = 0.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.01"))
	float ArmorRecoveryTickInterval = 1.0f;

	/** 장갑 소진 후 마지막 HP 또는 장갑 피해부터 회복까지의 대기 시간입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float BrokenArmorRecoveryDelay = 5.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0", ClampMax="1.0"))
	float BrokenArmorRecoveryRatio = 0.5f;

private:
	void UpdateRootMotionMode();
	TSet<ETerPlayerRootMotionSuppression> RootMotionSuppressions;

	void StopLightReaction();
	void HandleLightReactionEnded(UAnimMontage* Montage, bool bInterrupted, uint64 AnimationSerial);
	TWeakObjectPtr<UAnimInstance> LightReactionAnimInstance;
	TWeakObjectPtr<UAnimMontage> LightReactionMontage;
	uint64 LightReactionSerial = 0;

	void BroadcastHUDNoise(ETerHUDNoiseEvent Event);
#if !UE_BUILD_SHIPPING
	int32 CheatMode = 0;
	bool bInfiniteShield = false;
#endif

	UFUNCTION()
	void HandleHitReactionSound(FTerCombatReactionResult Result, FVector AttackDirection);

	void PlayDefenseCameraEffect(FGameplayTag EntryTag, float PlaybackDuration = 0.0f);
	void OpenDodgeInvulnerabilityWindow();
	void DisableJustDodgeDetector();
	void DestroyJustDodgeDetector();
	void CancelDodgeSlowMotion();
	void ScheduleArmorRecovery();
	void BeginArmorRecovery();
	void RecoverArmorTick();
	void RecoverBrokenArmor();
	void ClearArmorRecoveryTimers();

	bool bRegenerativeArmorBroken = false;
	bool bDodgeSucceeded = false;
	TWeakObjectPtr<ATerJustDodgeDetector> JustDodgeDetector;
	FGameplayTag LastHitSoundTag;
	FGuid DodgeInvulnerabilityHandle;
	FGuid DodgeSlowMotionHandle;
	FTerScreenEffectHandle JustDodgeScreenEffect;
	float DodgeElapsedTime = 0.0f;
	float DodgeInvulnerabilityStartTime = 0.0f;
	float DodgeInvulnerabilityEndTime = 0.0f;
	FTimerHandle ArmorRecoveryDelayTimerHandle;
	FTimerHandle ArmorRecoveryTickTimerHandle;
	FTimerHandle BrokenArmorRecoveryTimerHandle;
	FTimerHandle ChargePushEndTimerHandle;
};
