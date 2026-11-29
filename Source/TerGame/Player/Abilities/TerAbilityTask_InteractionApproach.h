#pragma once

#include "Abilities/Tasks/AbilityTask.h"
#include "Interaction/TerInteractionTypes.h"
#include "TerAbilityTask_InteractionApproach.generated.h"

class ATerCharacter;
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerInteractionApproachFinished, bool, bSucceeded);

/** Short approach or bounded facing adjustment. The owning ability retains execution and cancellation ownership. */
UCLASS()
class TERGAME_API UTerAbilityTask_InteractionApproach : public UAbilityTask
{
	GENERATED_BODY()
public:
	UTerAbilityTask_InteractionApproach();
	static UTerAbilityTask_InteractionApproach* Create(UGameplayAbility* Owner, const FTerInteractionOption& Option);
	static UTerAbilityTask_InteractionApproach* CreateWithPlan(UGameplayAbility* Owner,
		const FTerInteractionOption& Option, const FTerInteractionApproachPlan& Plan);
	virtual void Activate() override;
	virtual void TickTask(float DeltaTime) override;
	UPROPERTY(BlueprintAssignable)
	FTerInteractionApproachFinished Finished;
protected:
	virtual void OnDestroy(bool bInOwnerFinished) override;
private:
	UFUNCTION()
	void HandleMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);

	void Complete(bool bSucceeded);
	void ReleaseMovement(bool bStopMovement);
	UPROPERTY(Transient)
	FTerInteractionOption ActiveOption;
	TWeakObjectPtr<ATerCharacter> Character;
	FTerInteractionApproachPlan ApproachPlan;
	FTransform Goal = FTransform::Identity;
	FVector LastLocation = FVector::ZeroVector;
	float Elapsed = 0.0f;
	float StalledTime = 0.0f;
	float FacingYaw = 0.0f;
	bool bFacingOnly = false;
	bool bHasPlanOverride = false;
	bool bBraking = false;
	bool bCorrecting = false;
	bool bTurningInPlace = false;
	bool bOwnsMovement = false;
	bool bPreviousControllerYaw = false;
	bool bFinishing = false;
};
