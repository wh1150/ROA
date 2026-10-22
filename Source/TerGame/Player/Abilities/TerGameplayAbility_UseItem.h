#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TerGameplayAbility_UseItem.generated.h"

class ACharacter;
class UTerItemInstance;
class UTerInventoryManagerComponent;
class UAnimMontage;
struct FTerResolvedConsumableEffect;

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
	virtual bool ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayEventData* Payload) const override;

	/** Item-aware query for action availability; uses the same CanActivateAbility checks as event activation. */
	bool CanActivateAbilityForItem(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const UTerItemInstance* ItemInstance, FGameplayTagContainer* OptionalRelevantTags = nullptr) const;

protected:
	/** Extra time after the expected montage duration before cancelling a stuck item use. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item|Use", meta=(ClampMin="0.0", Units="s"))
	float MontageSafetyGraceTime = 1.0f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	virtual bool CanHandleItem(const UTerItemInstance& ItemInstance) const;
	virtual bool ResolveItemUse(const UTerItemInstance& ItemInstance, TArray<FTerResolvedConsumableEffect>& OutEffects,
		UAnimMontage*& OutMontage, FString& OutError) const;
	virtual bool PayItemUseCost(UTerInventoryManagerComponent& Inventory, UTerItemInstance& ItemInstance) const;

private:
	bool ApplyConsumable();
	bool StartUseSafetyTimer(const UAnimMontage& Montage, float PlayRate);
	void HandleUseSafetyTimeout();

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
	FTimerHandle UseSafetyTimer;

	/** GAS calls ShouldAbilityRespondToEvent immediately before CanActivateAbility. Consumed by that check. */
	mutable TWeakObjectPtr<const UTerItemInstance> ActivationCheckItem;
};
