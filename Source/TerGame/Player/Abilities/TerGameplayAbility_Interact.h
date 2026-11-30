#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Interaction/TerInteractionTypes.h"
#include "TerGameplayAbility_Interact.generated.h"

class UMotionWarpingComponent;

UCLASS()
class TERGAME_API UTerGameplayAbility_Interact : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_Interact();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	bool ExecuteSnapshot();
	void ConfigureMotionWarping();
	void ReleaseMotionWarping();
	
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

	UPROPERTY(Transient)
	FTerInteractionApproachPlan ApproachPlan;

	TWeakObjectPtr<UMotionWarpingComponent> InteractionMotionWarping;
	bool bCreatedMotionWarping = false;
	bool bApplied = false;
	bool bReceivedApplyEvent = false;
};
