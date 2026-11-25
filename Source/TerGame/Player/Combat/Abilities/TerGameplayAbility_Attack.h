#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Engine/HitResult.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/TerBurstModifierProvider.h"
#include "Engine/TimerHandle.h"
#include "Containers/Ticker.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerGameplayAbility_Attack.generated.h"

class UTerItemInstance;
class UTerComboComponent;
class UTerPlayerAttackComponent;
class UTerPlayerCombatComponent;
class UTerAttackMotionData;
class UTerBurstSlotUpgradeModuleData;
class UAbilityTask_PlayMontageAndWait;
class UAbilityTask_ApplyRootMotionConstantForce;
class UAnimMontage;
class UAudioComponent;
class UTerAnimNotifyState_PlayerAttackMovement;
class UTerAnimNotifyState_PlayerAttackSpeed;
class UTerAbilityTask_AttackSpeed;

/** Per-hit values resolved from the attack that actually plays. */
struct FTerAttackHitValues
{
	float DamageMultiplier = 0.0f;
	float PoiseDamage = 0.0f;
};

struct FTerAttackExecutionContext
{
	TWeakObjectPtr<const UTerAttackMotionData> AttackData;
	FTerEquipmentSlot EquipmentSlot;
	FGameplayTag AttackTag;
	FTerAttackHitValues HitValues;
};

USTRUCT()
struct FTerAttackFollowUpState
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerAttackMotionData>> Attacks;
	int32 NextIndex = 0;
};

USTRUCT()
struct FTerAttackChargeState
{
	GENERATED_BODY()

	TWeakObjectPtr<UTerPlayerCombatComponent> Combat;
	TWeakObjectPtr<UAudioComponent> SoundComponent;
	TWeakObjectPtr<class UTerChargedSheathComponent> Sheath;
	FTSTicker::FDelegateHandle ProgressTicker;
	double StartTime = 0.0;
	bool bBurstStarted = false;
};

USTRUCT()
struct FTerAttackMovementState
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> Task;
	TWeakObjectPtr<const UTerAnimNotifyState_PlayerAttackMovement> Window;
	TWeakObjectPtr<UTerPlayerCombatComponent> Combat;
};

/** Combo attacks, including sprint and jump weak attacks. */
UCLASS(Abstract)
class TERGAME_API UTerGameplayAbility_Attack : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_Attack();

	TConstArrayView<TObjectPtr<UTerBurstSlotUpgradeModuleData>> GetActiveBurstSlotUpgradeModules() const
	{
		return ActiveBurstSlotUpgradeModules;
	}
	FGameplayEventData MakeAttackEventData() const;

	void BeginAttackMovement(const UTerAnimNotifyState_PlayerAttackMovement* Source, float TotalDuration);
	void EndAttackMovement(const UTerAnimNotifyState_PlayerAttackMovement* Source);
	void BeginAttackSpeed(const UTerAnimNotifyState_PlayerAttackSpeed* Source);
	void EndAttackSpeed(const UTerAnimNotifyState_PlayerAttackSpeed* Source);
	bool UpdateAttackSpeed(float DeltaTime);

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** Resolves motion damage and Poise values; armor consumes receiver-resolved damage. */
	static FTerAttackHitValues ResolveHitValues(const UTerAttackMotionData& AttackData, float ImpactPower);

	/** Shared end classification for burst and attack end events: CanMove reached, or a non-cancelled end (D12/D125). */
	static bool IsAttackEndCompleted(bool bReachedCanMove, bool bWasCancelled) { return bReachedCanMove || !bWasCancelled; }
	/** Ter.Player.Event.Attack.Ended.{Completed|Cancelled}.{Weak|Strong|Burst}. */
	static FGameplayTag GetAttackEndEventTag(bool bCompleted, ETerAttackType AttackType);

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Attack")
	ETerAttackInput AttackInput = ETerAttackInput::Weak;

private:
	void StopJumpAttack();
	void StartStrongJumpAttackEnd();
	UFUNCTION()
	void OnJumpAttackLanded(const FHitResult& Hit);
	TWeakObjectPtr<UTerPlayerCombatComponent> JumpAttackCombat;
	bool bJumpAttackLanded = false;
	bool bStrongJumpAttackEndStarted = false;

	void BlendAttackSpeed(float TargetRate, float Duration);
	void ResetAttackSpeed();
	TWeakObjectPtr<const UTerAnimNotifyState_PlayerAttackSpeed> AttackSpeedWindow;
	TWeakObjectPtr<UAnimMontage> AttackSpeedMontage;
	int32 AttackSpeedMontageInstanceId = INDEX_NONE;
	float AttackSpeedBaseRate = 1.0f;
	float AttackSpeedBlendStartRate = 1.0f;
	float AttackSpeedTargetRate = 1.0f;
	float AttackSpeedBlendDuration = 0.0f;
	float AttackSpeedBlendElapsed = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<UTerAbilityTask_AttackSpeed> AttackSpeedTask;

	const UTerItemInstance* GetAttackWeapon() const;
	void NotifyAttackStarted();
	bool bBurstUseEventSent = false;
	bool bBurstExecutionStarted = false;
	bool bBurstEndEventSent = false;
	/** Set by OnCanMove for every attack (not only bursts); also decides the attack end event. */
	bool bHasReachedBurstCanMove = false;
	/** An attack started in this activation and its end event is still owed. */
	bool bAttackEndEventPending = false;
	FTerBurstModifiers ActiveBurstModifiers;
	int32 LastFollowUpEventStage = 0;
	void NotifyBurstCharge(FGameplayTag EventTag);
	void SetActiveAttack(const FGameplayTag& AttackTag, const UTerAttackMotionData* AttackData);

	UFUNCTION()
	void HandleAttackTraceHit(const FHitResult& HitResult, FGameplayTag ReactionStageOverride, ETerHitStopOverride HitStopOverride);

	UFUNCTION()
	void HandleArmorTraceHit(const FHitResult& HitResult, FGameplayTag ReactionStageOverride, ETerHitStopOverride HitStopOverride);
	void HandleAttackTraceStarted(const FVector& Base, const FVector& Tip);
	void ResetAttackTraceHits();

	void OnTransitionReady();
	void OnCanMove();
	void CheckMontageEnd();
	void PlayAttackMontage();
	void PlayFollowUpAttack(const UTerAttackMotionData* AttackData);
	void ApplyPoiseMultiplier(float Multiplier);
	void ClearPoiseMultiplier();
	void RestoreChargeRootMotion();
	bool TickChargeProgress(float DeltaTime);
	void BroadcastBurstProgress();
	void EndBurstCharge(bool bBurstExecuted);

	UFUNCTION()
	void OnChargeInputAccepted();

	UFUNCTION()
	void OnChargeCompleted();

	void PlayChargeSound(bool bComplete);
	void StopChargeSound();

	UFUNCTION()
	void OnChargeReleased(float TimeHeld);

	UFUNCTION()
	void OnMontageCompleted();

	UFUNCTION()
	void OnMontageCancelled();

	TWeakObjectPtr<UTerComboComponent> ActiveCombo;
	TWeakObjectPtr<UTerPlayerAttackComponent> ActiveTrace;
	TMap<TWeakObjectPtr<AActor>, TSharedPtr<FTerCombatSwingTargetState>> SwingTargetStates;
	TWeakObjectPtr<UTerPoiseComponent> ActivePoise;
	FTerHyperArmorHandle PoiseHandle;
	FTerAttackExecutionContext AttackContext;
	UPROPERTY()
	TArray<TObjectPtr<UTerBurstSlotUpgradeModuleData>> ActiveBurstSlotUpgradeModules;
	UPROPERTY(Transient)
	FTerAttackFollowUpState FollowUpState;
	UPROPERTY(Transient)
	FTerAttackChargeState ChargeState;
	UPROPERTY(Transient)
	FTerAttackMovementState MovementState;

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> AttackMontageTask;

	FTimerHandle MontageEndTimer;
};
