#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Animation/AnimEnums.h"
#include "TerGameplayAbility_Dash.generated.h"

class UAnimInstance;
class UTerCharacterMovementComponent;
class UTerPlayerCombatComponent;

UCLASS()
class TERGAME_API UTerGameplayAbility_Dash : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_Dash();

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

private:
	UFUNCTION()
	void OnDashFinished();

	void BroadcastDashState(bool bStarted);

	TWeakObjectPtr<UTerCharacterMovementComponent> ActiveMovement;
	TWeakObjectPtr<UTerPlayerCombatComponent> ActiveCombat;
	TWeakObjectPtr<UAnimInstance> DashAnimInstance;
	TEnumAsByte<ERootMotionMode::Type> PreviousRootMotionMode = ERootMotionMode::NoRootMotionExtraction;
};
