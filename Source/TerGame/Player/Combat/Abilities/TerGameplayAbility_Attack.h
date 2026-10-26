#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Engine/HitResult.h"
#include "Animation/AnimEnums.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/TerBurstModifierProvider.h"
#include "Engine/TimerHandle.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerGameplayAbility_Attack.generated.h"

class UTerItemInstance;
class UTerComboComponent;
class UTerAttackTraceComponent;
class UTerAttackMotionData;
class UAbilityTask_WaitDelay;
class UAbilityTask_PlayMontageAndWait;
class UAbilityTask_ApplyRootMotionConstantForce;
class UAnimInstance;
class UAudioComponent;
class UTerAnimNotifyState_AttackMovement;

/** Per-hit values resolved from the attack that actually plays. */
struct FTerAttackHitValues
{
	float DamageMultiplier = 0.0f;
	float PoiseDamage = 0.0f;
};

/** Ground-only combo attacks. */
UCLASS(Abstract)
class TERGAME_API UTerGameplayAbility_Attack : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_Attack();

	void BeginAttackMovement(const UTerAnimNotifyState_AttackMovement* Source, float TotalDuration);
	void EndAttackMovement(const UTerAnimNotifyState_AttackMovement* Source);

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** Resolves motion damage and Poise values; armor consumes receiver-resolved damage. */
	static FTerAttackHitValues ResolveHitValues(const UTerAttackMotionData& AttackData, float ImpactPower);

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
	const UTerItemInstance* GetAttackWeapon() const;
	FGameplayEventData MakeAttackEventData() const;
	void NotifyAttackStarted();
	bool bBurstUseEventSent = false;
	bool bBurstExecutionStarted = false;
	bool bBurstEndEventSent = false;
	bool bHasReachedBurstCanMove = false;
	FTerBurstModifiers ActiveBurstModifiers;
	int32 LastFollowUpEventStage = 0;
	void NotifyBurstCharge(FGameplayTag EventTag);
	void SetActiveAttack(const FGameplayTag& AttackTag, const UTerAttackMotionData* AttackData);

	UFUNCTION()
	void HandleAttackTraceHit(const FHitResult& HitResult, FGameplayTag ReactionStageOverride);

	UFUNCTION()
	void HandleArmorTraceHit(const FHitResult& HitResult, FGameplayTag ReactionStageOverride);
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
	TWeakObjectPtr<UTerAttackTraceComponent> ActiveTrace;
	TMap<TWeakObjectPtr<AActor>, TSharedPtr<FTerCombatSwingTargetState>> SwingTargetStates;
	TWeakObjectPtr<UTerPoiseComponent> ActivePoise;
	FTerHyperArmorHandle PoiseHandle;
	TWeakObjectPtr<const UTerAttackMotionData> ActiveAttackData;
	UPROPERTY()
	TArray<TObjectPtr<UTerAttackMotionData>> PendingFollowUpAttacks;
	int32 NextFollowUpIndex = 0;
	TWeakObjectPtr<UAnimInstance> ChargeAnimInstance;
	TWeakObjectPtr<UAudioComponent> ChargeSoundComponent;
	TWeakObjectPtr<const UTerAnimNotifyState_AttackMovement> ActiveMovementWindow;
	TWeakObjectPtr<UAnimInstance> MovementAnimInstance;
	TEnumAsByte<ERootMotionMode::Type> PreviousMovementRootMotionMode = ERootMotionMode::NoRootMotionExtraction;
	TEnumAsByte<ERootMotionMode::Type> PreviousChargeRootMotionMode = ERootMotionMode::NoRootMotionExtraction;

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> AttackMontageTask;

	UPROPERTY()
	TObjectPtr<UAbilityTask_WaitDelay> ChargeDelayTask;

	UPROPERTY()
	TObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> AttackMovementTask;

	double ChargeStartTime = 0.0;
	FTimerHandle MontageEndTimer;
	FTimerHandle BurstProgressTimer;
	bool bBurstChargeStarted = false;
	FTerEquipmentSlot ActiveEquipmentSlot = FTerEquipmentSlot();
	FGameplayTag ActiveAttackTag;
	FTerAttackHitValues ActiveHitValues;
};
