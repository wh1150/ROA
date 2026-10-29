#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Interaction/TerInteractionTypes.h"
#include "TerGameplayAbility_Interact.generated.h"

UCLASS()
class TERGAME_API UTerGameplayAbility_Interact : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_Interact();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

private:
	bool ExecuteSnapshot();
	
	UFUNCTION()
	void HandleApproachFinished(bool bSucceeded);
	
	UFUNCTION()
	void HandleDamaged(FGameplayEventData Payload);

	UFUNCTION()
	void HandleApplyEvent(FGameplayEventData Payload);

	UFUNCTION()
	void HandleMontageCompleted();

	UFUNCTION()
	void HandleMontageInterrupted();

	UPROPERTY(Transient)
	FTerInteractionOption ActiveOption;
	bool bApplied = false;
};
