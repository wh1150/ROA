#pragma once

#include "Combat/Component/TerCombatComponent.h"
#include "Curves/CurveFloat.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Containers/Ticker.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/TerPlayerUIMessages.h"
#include "TerPlayerCombatComponent.generated.h"

class ATerCharacter;
class ATerJustDodgeDetector;
class UTerGuardMotionData;
class UNiagaraSystem;
struct FOnAttributeChangeData;
struct FGameplayEffectSpec;
struct FActiveGameplayEffectHandle;
struct FTerEnemyDeathMessage;

/** 빈사 판정 결과. Severity는 Warning 임계값에서 0, HP 0에서 1이다. */
struct FTerLowHealthEvaluation
{
	ETerLowHealthStage Stage = ETerLowHealthStage::None;
	float Severity = 0.0f;
	float Desaturation = 0.0f;
};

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
	virtual void HandleAttackResolved(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		const FTerDamageResolution& Resolution) override;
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
	void SetGuardMotionData(const UTerGuardMotionData* Data);
	UNiagaraSystem* GetBulletSliceEffect() const;
	UNiagaraSystem* GetBulletDeflectionTrailEffect() const;
	UNiagaraSystem* GetBulletDeflectionSmokeEffect() const;
	UNiagaraSystem* GetBulletReflectImpactEffect() const;
	bool IsLightGuardReaction() const;
	/** Incoming attack classification, valid while HandleDamageResolved dispatches the guard reaction. */
	bool IsMovingParryAttack() const { return bResolvingMovingParryAttack; }
	bool IsRangedParryAttack() const { return bResolvingRangedParryAttack; }
	bool IsResolvingDirectionalGuard() const { return bResolvingDirectionalGuard; }
	bool IsPerfectGuardMontagePlaying() const;
	void ResetPerfectGuardSequence();
	void HandlePerfectGuardMovementInput();

	/** Clears only regenerative armor recovery state; death and other combat states are unchanged. */
	void ResetRegenerativeArmorRecovery();

	/** HP 비율(0~1)을 빈사 단계로 판정한다. 사망은 호출자가 따로 처리한다. */
	static FTerLowHealthEvaluation EvaluateLowHealth(float HealthRatio, float WarningThreshold,
		float CriticalThreshold, float DesaturationThreshold);
	ETerLowHealthStage GetLowHealthStage() const { return LowHealthStage; }
	bool IsInitializedWithAbilitySystem(const UAbilitySystemComponent* AbilitySystem) const
	{
		return GetInitializedAbilitySystem() == AbilitySystem;
	}

	/** Guard cancellation follows the requested stage rules. */
	bool CanEnterGuard() const;
	bool TryInterruptReactionForGuard();
	/** 돌진 연속 타격으로 생긴 경직은 단계와 관계없이 대시로 끊을 수 있다. */
	virtual bool CanCancelReactionWithDash() const override;

	void ApplyChargeHitFeedback(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution);
	void StopChargePush();
	/** 억제 상태가 모두 해제되면 몽타주 루트모션을 허용합니다. */
	void SetRootMotionSuppressed(ETerPlayerRootMotionSuppression Reason, bool bSuppressed);
	
	// rifle walker 확정 저스트 회피 판정에 사용
	bool TryConfirmWarningJustDodge(AActor* Attacker, const FVector& AttackDirection);
	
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
	virtual FTerCombatReactionResult ResolveHitReaction(const FTerCombatHitData& CombatHitData,
		const FTerDamageResolution& Resolution) const override;
	virtual bool BeginReaction(const FTerCombatReactionResult& Result, const FVector& AttackDirection,
		const FTerCombatReactionMontages* OneShotMontages = nullptr, bool bRestartSameReaction = false) override;
	virtual bool PlayReactionAnimation(
		const FTerCombatReactionResult& Result,
		const FVector& AttackDirection,
		const FTerCombatReactionMontages* OneShotMontages = nullptr) override;

	/** Delay measured in shared Player seconds. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float ArmorRecoveryDelay = 3.0f;

	/** Base fraction of max shield recovered per second; RegenerativeArmorRecoveryRateBonusPercent adds percentage points (10 adds 0.1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float ArmorRecoveryRatePerSecond = 0.1f;

	/** Recovery interval measured in shared Player seconds. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.01"))
	float ArmorRecoveryTickInterval = 1.0f;

	/** 장갑 소진 후 마지막 HP 또는 장갑 피해부터 회복까지의 Player 기준 대기 시간입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float BrokenArmorRecoveryDelay = 5.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0", ClampMax="1.0"))
	float BrokenArmorRecoveryRatio = 0.5f;

	/** 이 HP 비율 이하에서 빈사(Warning)에 들어간다. 진입 효과음, 지속 화면 연출, 심장 박동을 시작한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Low Health", meta=(ClampMin="0.01", ClampMax="1"))
	float LowHealthWarningThreshold = 0.3f;

	/** 이 HP 비율 이하에서 Critical 단계다. HUD의 Danger 표시가 이 단계를 따른다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Low Health", meta=(ClampMin="0.01", ClampMax="1"))
	float LowHealthCriticalThreshold = 0.15f;

	/** 이 HP 비율 이하에서 월드 탈색이 시작된다. 최대 탈색량은 HUD 위젯 설정을 따른다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Low Health", meta=(ClampMin="0.01", ClampMax="1"))
	float LowHealthDesaturationThreshold = 0.15f;

	/** Warning 임계값에서의 심장 박동 간격(게임 초). 가장 느린 박동이다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Low Health", meta=(ClampMin="0.05", Units="s"))
	float HeartbeatIntervalAtWarning = 1.2f;

	/** HP 0에 가까울 때의 심장 박동 간격(게임 초). 사이 구간은 Severity로 선형 보간한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Low Health", meta=(ClampMin="0.05", Units="s"))
	float HeartbeatIntervalAtZero = 0.45f;

private:
	UPROPERTY()
	TObjectPtr<UAnimMontage> MuleDiveMontage;
	bool bResolvingMuleDive = false;
	FTimerHandle MuleDiveAirTimer;
	void HoldMuleDivePose();
	UFUNCTION()
	void LandMuleDive(const FHitResult& Hit);
	void ClearMuleDiveLanding();
	TWeakObjectPtr<const UTerGuardMotionData> GuardMotionData;
	bool PlayPerfectGuardReaction(const FVector& AttackDirection);
	void CapturePerfectGuardAfterimage(const ATerCharacter& Character, const UTerGuardMotionData& Data);
	UAnimMontage* SelectPerfectGuardMontage(bool bUpperBody, bool bRight) const;
	void HandlePerfectGuardMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted, int32 MontageInstanceId);

	UFUNCTION()
	void HandlePerfectGuardMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	TWeakObjectPtr<UAnimInstance> PerfectGuardAnimInstance;
	TWeakObjectPtr<UAnimMontage> ActivePerfectGuardMontage;
	int32 PerfectGuardMontageInstanceId = INDEX_NONE;
	double PerfectGuardSequenceStartTime = 0.0;
	bool bResolvingMovingParryAttack = false;
	bool bResolvingRangedParryAttack = false;
	bool bResolvingBulletSlice = false;
	TWeakObjectPtr<UAnimMontage> LastBulletSliceMontage;
	bool bResolvingDirectionalGuard = false;
	bool bPerfectGuardAllowsMovement = false;
	bool bPerfectGuardUsesUpperBody = false;
	TWeakObjectPtr<UAnimMontage> LastPerfectGuardLeftMontage;
	TWeakObjectPtr<UAnimMontage> LastPerfectGuardRightMontage;
	TWeakObjectPtr<UAnimMontage> LastMovingPerfectGuardLeftMontage;
	TWeakObjectPtr<UAnimMontage> LastMovingPerfectGuardRightMontage;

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

	void PlayDefenseCameraEffect(FGameplayTag EntryTag, float PlaybackDuration = 0.0f, bool bSuppressAlign = false);
	void OpenDodgeInvulnerabilityWindow();
	void DisableJustDodgeDetector();
	void DestroyJustDodgeDetector();
	void CancelDodgeSlowMotion();
	void BeginJustDodgeState(float Duration);
	void EndJustDodgeState();
	void UpdateCombatTickEnabled();
	void UpdateArmorRecovery();
	void ScheduleArmorRecovery();
	void HandleMaxArmorChanged(const FOnAttributeChangeData& Data);
	/** 초기화 또는 데이터 복원 후 부족한 실드의 회복을 예약한다. 기존 회복·파괴 대기는 유지한다. */
	void RefreshRegenerativeArmorRecovery();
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
	FTSTicker::FDelegateHandle JustDodgeStateTickerHandle;
	float DodgeElapsedTime = 0.0f;
	float DodgeInvulnerabilityStartTime = 0.0f;
	float DodgeInvulnerabilityEndTime = 0.0f;
	// Deadlines on the shared Player clock; negative values mean inactive.
	double ArmorRecoveryDelayEndTime = -1.0;
	double NextArmorRecoveryTime = -1.0;
	double BrokenArmorRecoveryEndTime = -1.0;
	FTimerHandle ChargePushEndTimerHandle;
	// 현재 PoiseBroken 경직이 돌진 피격으로 시작됐는가. 경직 단계와 관계없이 가드·대시로 끊을 수 있다.
	bool bChargeReactionCancelable = false;
	bool bBeginningChargeReaction = false;

	// --- 빈사: Health 변화를 구독해 단계를 판정하고, 박동마다 효과음과 화면 연출을 함께 재생한다.
	void HandleAbilitySystemReady();
	void HandleHealthAttributeChanged(const FOnAttributeChangeData& Data);
	// --- 회복 GE 적용 시점의 효과음·화면 연출. HP 변화와 무관하게 적용될 때마다 재생한다.
	// 파괴 상태에서 실드 회복 GE가 적용되면 파괴 회복을 취소하고 자연 회복 대기를 시작한다. 그 외에는 회복음을 낸다.
	void HandleEffectAppliedToSelf(UAbilitySystemComponent* Source, const FGameplayEffectSpec& Spec,
		FActiveGameplayEffectHandle Handle);
	void HandleHealthRequest(FGameplayTag Channel, const FTerPlayerUIHealthRequest& Request);
	// --- 적 처치 메시지를 받아 KillShieldRecovery 만큼 실드를 회복한다. 파괴 상태면 파괴 대기를 끝내고 자연 회복 대기를 시작한다.
	void HandleEnemyDeath(FGameplayTag Channel, const FTerEnemyDeathMessage& Message);
	void UnbindLowHealth();
	void UpdateLowHealth(bool bForceBroadcast = false);
	void PlayHeartbeat();
	void StopLowHealthPresentation();
	void BroadcastLowHealth() const;

	ETerLowHealthStage LowHealthStage = ETerLowHealthStage::None;
	float LowHealthSeverity = 0.0f;
	float LowHealthDesaturation = 0.0f;
	bool bLowHealthDead = false;
	TWeakObjectPtr<UAbilitySystemComponent> LowHealthAbilitySystem;
	FDelegateHandle HealthChangedHandle;
	FDelegateHandle MaxHealthChangedHandle;
	FDelegateHandle MaxArmorChangedHandle;
	FDelegateHandle PlayerStateRestoredHandle;
	FDelegateHandle EffectAppliedHandle;
	FGameplayMessageListenerHandle HealthRequestListener;
	FGameplayMessageListenerHandle EnemyDeathListener;
	FTimerHandle HeartbeatTimerHandle;
	FTerScreenEffectHandle LowHealthScreenEffect;
};
