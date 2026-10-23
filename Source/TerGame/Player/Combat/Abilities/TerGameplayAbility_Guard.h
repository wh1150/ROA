#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Animation/AnimEnums.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Engine/TimerHandle.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TerGameplayAbility_Guard.generated.h"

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
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FTerGearAttributeTestAccess;
#endif
	/** The last attacked weapon guards first, Katana before any attack; the other weapon is the fallback. */
	static const UTerGuardMotionData* ResolveGuardMotion(
		const FGameplayAbilityActorInfo* ActorInfo,
		FTerEquipmentSlot& OutEquipmentSlot);

	void EnterGuard(bool bPlayStartMontage);
	void ReleaseGuard();
	void SetGuarding(bool bEnable);
	void OpenPerfectGuardWindow();
	void ClosePerfectGuardWindow();
	void PreparePerfectGuardMontage();
	void PrepareGuardHitMontage();
	void ApplyGuardImpact(bool bPerfectGuard, const FVector& AttackDirection);

	UFUNCTION()
	void EndGuardPushback();

	UFUNCTION()
	void HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);

	UFUNCTION()
	void HandleCombatReactionFinished(FTerCombatReactionResult Result);

	void HandleEndMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	TWeakObjectPtr<UTerPlayerCombatComponent> ActiveCombat;
	FGuid PerfectGuardWindowHandle;
	FTimerHandle PerfectGuardTimer;
	TWeakObjectPtr<UAnimInstance> GuardAnimInstance;
	TEnumAsByte<ERootMotionMode::Type> PreviousPushbackRootMotionMode = ERootMotionMode::NoRootMotionExtraction;

	TWeakObjectPtr<UTerCharacterMovementComponent> GuardPushbackMovement;
	uint16 GuardPushbackSourceID = 0;
	FTimerHandle GuardPushbackTimer;

	TWeakObjectPtr<UAnimMontage> PreparedPerfectGuardMontage;
	// Keep the last played montage across guard activations and weapon changes.
	TWeakObjectPtr<UAnimMontage> LastPerfectGuardMontage;

	UPROPERTY(Transient)
	TObjectPtr<const UTerGuardMotionData> ActiveGuardMotion;

	FTerEquipmentSlot ActiveEquipmentSlot = FTerEquipmentSlot();
	bool bGuarding = false;
	bool bReleasing = false;
	bool bReleasePending = false;
	bool bRecentPerfectGuard = false;
};
