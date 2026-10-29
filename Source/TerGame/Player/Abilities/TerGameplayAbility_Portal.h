#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Interaction/TerPortalTypes.h"
#include "TerGameplayAbility_Portal.generated.h"

class AController;
class UTerInteractionAction_Portal;

/** One authority/local portal operation; removed from the PlayerState ASC on end. */
UCLASS()
class TERGAME_API UTerGameplayAbility_Portal : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_Portal();
	static bool Start(ATerCharacter* Character, AActor* Target, UTerInteractionAction_Portal* Action);
	static void AbortForCharacter(ATerCharacter* Character);
	void NotifyFogCovered();
	void NotifyFogRevealed();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	enum class EPhase : uint8
	{
		Approaching,
		Covering,
		Holding,
		Revealing
	};

	bool IsSessionCurrent() const;
	void Abort();
	void BeginReveal();
	void HandleCoverTimeout();
	void BroadcastPresentation(ETerPortalPresentationEvent Event);
	void HandleInvalidState(FGameplayTag Tag, int32 Count);

	UFUNCTION()
	void HandleApproachFinished(bool bSucceeded);
	UFUNCTION()
	void HandleDamaged(FGameplayEventData Payload);
	UFUNCTION()
	void HandleActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason);

	UPROPERTY(Transient)
	TObjectPtr<UTerInteractionAction_Portal> PortalAction;

	TWeakObjectPtr<ATerCharacter> PortalCharacter;
	TWeakObjectPtr<AActor> PortalTarget;
	TWeakObjectPtr<AController> PortalController;
	TWeakObjectPtr<UAbilitySystemComponent> PortalASC;
	TWeakObjectPtr<UWorld> PortalWorld;
	FDelegateHandle DeadHandle;
	FDelegateHandle ReactingHandle;
	FDelegateHandle GuardStunHandle;
	FTimerHandle FogTimer;
	EPhase Phase = EPhase::Approaching;
	uint8 PreviousMovementMode = 0;
	uint8 PreviousCustomMode = 0;
	bool bPreviousControllerYaw = false;
	bool bInputLocked = false;
	bool bMovementLocked = false;
	bool bFogActive = false;
	bool bEnding = false;
};
