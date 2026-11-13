#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Engine/TimerHandle.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TerGameplayAbility_Guard.generated.h"

class UNiagaraComponent;
class UCurveFloat;
class UAnimInstance;
class UAnimMontage;
class UTerGuardMotionData;
class UTerCharacterMovementComponent;

/**
 * Hold-to-guard on the ground.
 * Perfect Guard windows follow player input; recovery windows come from montage notifies,
 * and the hold pose and guard locomotion come from the shared AnimBP blend space.
 */
UCLASS()
class TERGAME_API UTerGameplayAbility_Guard : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_Guard();
	/** 활성 가드의 퍼펙트 패링 반응·해제 후딜을 드론 탑승으로 끊을 수 있는가. */
	bool CanCancelIntoRide() const;

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility, bool bWasCancelled) override;
	virtual void InputPressed(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) override;
	virtual void InputReleased(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) override;

private:
	friend class FTerDroneParryMountTest;
	bool bPerfectGuardRideCancel = false;
	/** The last attacked weapon guards first, Katana before any attack; the other weapon is the fallback. */
	static const UTerGuardMotionData* ResolveGuardMotion(
		const FGameplayAbilityActorInfo* ActorInfo,
		FTerEquipmentSlot& OutEquipmentSlot);

	/** bAllowPerfectGuardWindow false: plain guard only, for the automatic re-entry after a heavy knockback. */
	void EnterGuard(bool bPlayStartMontage, bool bAllowPerfectGuardWindow = true);
	void ReleaseGuard();
	void SetGuarding(bool bEnable);
	void OpenPerfectGuardWindow();
	void ClosePerfectGuardWindow();
	void PreparePerfectGuardMontage();
	void PrepareGuardHitMontage();
	void PlayLightGuardHitMontage();
	void StopLightGuardHitMontage();
	void ApplyGuardImpact(bool bPerfectGuard, const FVector& AttackDirection);
	/** Fixed-distance pushback for a normal guard against a Heavy attack; the montage moves to its end section afterwards. */
	void ApplyHeavyGuardImpact(const FVector& AttackDirection);
	void StartGuardPushback(const FVector& AttackDirection, float Distance, float Duration, UCurveFloat* Curve);
	void FinishHeavyGuardPushback();
	void StopHeavyGuardCameraEffect();
	void StartHeavyGuardDust();
	void StopHeavyGuardDust();

	UFUNCTION()
	void EndGuardPushback();

	UFUNCTION()
	void HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);

	UFUNCTION()
	void HandleCombatReactionFinished(FTerCombatReactionResult Result);

	void HandleEndMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void HandleHeavyGuardMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	void HandleHeavyGuardMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	/** A heavy knockback ends the guard at its CanMove; the guard input then decides at the montage end. */
	void BeginHeavyKnockbackRecovery();
	void FinishHeavyKnockbackRecovery();

	TWeakObjectPtr<UTerPlayerCombatComponent> ActiveCombat;
	FGuid PerfectGuardWindowHandle;
	FTimerHandle PerfectGuardTimer;
	TWeakObjectPtr<UAnimInstance> GuardAnimInstance;

	TWeakObjectPtr<UTerCharacterMovementComponent> GuardPushbackMovement;
	uint16 GuardPushbackSourceID = 0;
	FTimerHandle GuardPushbackTimer;
	FTimerHandle HeavyGuardEndTimer;
	FTerScreenEffectHandle ActiveHeavyGuardScreenEffect;
	TArray<TWeakObjectPtr<UNiagaraComponent>> HeavyGuardDustComponents;

	TWeakObjectPtr<UAnimMontage> PreparedPerfectGuardMontage;
	// Keep the last played montage across guard activations and weapon changes.
	TWeakObjectPtr<UAnimMontage> LastPerfectGuardMontage;
	TWeakObjectPtr<const UTerGuardMotionData> LastAfterimageGuardMotion;
	int32 LastAfterimagePoseIndex = INDEX_NONE;
	TWeakObjectPtr<UAnimMontage> LastLightGuardHitMontage;
	TWeakObjectPtr<UAnimMontage> ActiveLightGuardHitMontage;

	UPROPERTY(Transient)
	TObjectPtr<const UTerGuardMotionData> ActiveGuardMotion;

	FTerEquipmentSlot ActiveEquipmentSlot = FTerEquipmentSlot();
	bool bGuarding = false;
	bool bReleasing = false;
	bool bReleasePending = false;
	bool bRecentPerfectGuard = false;
	enum class EHeavyKnockbackPhase : uint8
	{
		None,
		/** Pushed back by a heavy knockback; the guard is stunned. */
		Knockback,
		/** After CanMove: guard ended, waiting for the montage to finish before re-entering or ending. */
		Recovery,
	};
	EHeavyKnockbackPhase HeavyKnockbackPhase = EHeavyKnockbackPhase::None;
};
