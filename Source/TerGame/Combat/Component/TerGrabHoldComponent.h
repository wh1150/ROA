#pragma once

#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "GameplayTagContainer.h"
#include "TerGrabHoldComponent.generated.h"

class ACharacter;
class AController;
class UAbilitySystemComponent;
class USceneComponent;

/** Owns one captive, its action block and attachment. No recurring work while holding. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerGrabHoldComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerGrabHoldComponent();

	UFUNCTION(BlueprintCallable, Category="Ter|Grab")
	// Position follows the socket; rotation offsets upright facing toward the captor.
	bool Capture(ACharacter* Player, USceneComponent* Anchor, FName Socket,
		FVector RelativeLocation, FRotator RelativeRotation, float MaxDuration);

	UFUNCTION(BlueprintCallable, Category="Ter|Grab")
	void Release();

	UFUNCTION(BlueprintPure, Category="Ter|Grab")
	ACharacter* GetCapturedCharacter() const;

	bool IsHolding() const { return bHolding; }
	FSimpleMulticastDelegate OnReleased;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
	void HandleInvalidState(FGameplayTag Tag, int32 Count);
	UFUNCTION()
	void HandlePlayerEndPlay(AActor* Actor, EEndPlayReason::Type Reason);

	TWeakObjectPtr<ACharacter> CapturedCharacter;
	TWeakObjectPtr<USceneComponent> HoldAnchor;
	TWeakObjectPtr<AController> LockedController;
	TWeakObjectPtr<UAbilitySystemComponent> PlayerASC;
	TWeakObjectPtr<UAbilitySystemComponent> CaptorASC;
	FGameplayTagContainer BlockedActions;
	FDelegateHandle PlayerDeadHandle;
	FDelegateHandle PlayerReactionHandle;
	FDelegateHandle CaptorDeadHandle;
	FDelegateHandle CaptorCombatDeadHandle;
	FTimerHandle HoldTimeout;
	FVector CaptureLocation = FVector::ZeroVector;
	ECollisionEnabled::Type PreviousCollision = ECollisionEnabled::QueryAndPhysics;
	bool bPreviousControllerYaw = false;
	bool bPreviousAbsoluteRotation = false;
	bool bHolding = false;
	bool bActionBlockOwned = false;
	bool bMovementLocked = false;
	bool bInputLocked = false;
	bool bAttached = false;
};
