#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TerGameplayAbility_Guard.generated.h"

class UAnimInstance;
class UAnimMontage;
class UTerGuardMotionData;

/**
 * Hold-to-guard on the ground.
 * Perfect Guard and recovery windows come from notifies on the weapon's guard montages,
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
	/** The last attacked weapon guards first, Katana before any attack; the other weapon is the fallback. */
	static const UTerGuardMotionData* ResolveGuardMotion(
		const FGameplayAbilityActorInfo* ActorInfo,
		ETerEquipmentSlot& OutEquipmentSlot);

	void EnterGuard(bool bPlayStartMontage);
	void ReleaseGuard();
	void SetGuarding(bool bEnable);

	UFUNCTION()
	void HandleCombatReaction(ETerCombatReaction Reaction, FVector AttackDirection);

	UFUNCTION()
	void HandleCombatReactionFinished(ETerCombatReaction Reaction);

	void HandleEndMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	TWeakObjectPtr<UTerCombatComponent> ActiveCombat;
	TWeakObjectPtr<UAnimInstance> GuardAnimInstance;

	UPROPERTY(Transient)
	TObjectPtr<const UTerGuardMotionData> ActiveGuardMotion;

	ETerEquipmentSlot ActiveEquipmentSlot = ETerEquipmentSlot::None;
	bool bGuarding = false;
	bool bReleasing = false;
	bool bReleasePending = false;
	bool bRecentPerfectGuard = false;
};
