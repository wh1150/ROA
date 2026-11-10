#pragma once

#include "Components/ActorComponent.h"
#include "Engine/HitResult.h"
#include "TerDroneKickRecoveryComponent.generated.h"

class ACharacter;
class UAnimInstance;
class UAnimMontage;

/** Keeps the drone kick's airborne recovery until the character actually lands. */
UCLASS()
class TERGAME_API UTerDroneKickRecoveryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerDroneKickRecoveryComponent();
	static void Start(ACharacter* Character, UAnimMontage* Montage);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleLanded(const FHitResult& Hit);
	UFUNCTION()
	void HandleMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	void Finish();
	void Cleanup();
	TWeakObjectPtr<UAnimInstance> Animation;
	TWeakObjectPtr<UAnimMontage> RecoveryMontage;
	bool bRotationLocked = false;
	bool bPreviousControllerYaw = false;
};
