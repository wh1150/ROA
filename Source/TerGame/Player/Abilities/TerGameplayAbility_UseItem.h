#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TerGameplayAbility_UseItem.generated.h"

class ACharacter;
class UTerItemInstance;

UCLASS()
class TERGAME_API UTerGameplayAbility_UseItem : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_UseItem();
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	bool ApplyConsumable();

	UFUNCTION()
	void HandleApplyEvent(FGameplayEventData Payload);

	UFUNCTION()
	void HandleMontageCompleted();

	UFUNCTION()
	void HandleMontageInterrupted();

	UFUNCTION()
	void HandleMovementModeChanged(ACharacter* Character, EMovementMode PreviousMovementMode, uint8 PreviousCustomMode);

	void UnbindMovementModeChanged();

	UPROPERTY(Transient)
	TObjectPtr<UTerItemInstance> ActiveItemInstance;

	UPROPERTY(Transient)
	TWeakObjectPtr<ACharacter> MovementModeSource;

	bool bApplyEventReceived = false;
	bool bApplied = false;
};
