#pragma once

#include "CoreMinimal.h"
#include "TerWalkerAIController.h"
#include "TerMeleeWalkerAIController.generated.h"

class ATeMeleerWalkerCharacter;

DECLARE_DELEGATE_OneParam(FOnChargeMoveFinished, const FPathFollowingResult&);

UCLASS()
class TERENEMY_API ATerMeleeWalkerAIController : public ATerWalkerAIController
{
	GENERATED_BODY()

public:
	ATerMeleeWalkerAIController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	ATeMeleerWalkerCharacter* GetMeleeEnemy() const;
	bool StartApproach();
	bool StartChase();
	void CheckApproachDistance();
	void CheckNeedChase();
	bool StartBackStep();
	bool StartStrafe();
	bool DecideAndRequestApproachOrStrafe();
	virtual void CancelCombatMovement() override;
	EPathFollowingRequestResult::Type StartChargeMovement(float AcceptanceRadius);
	void StopChargeMovement();

	FOnChargeMoveFinished OnChargeMoveFinished;

protected:
	virtual void HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;
	virtual void ClearCombatDelegates() override;

private:
	FTimerHandle CheckApproachDistanceTimerHandle;
	FTimerHandle CheckNeedChaseTimerHandle;
	FAIRequestID ApproachRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID BackStepRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID StrafeRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID ChaseRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID ChargeRequestID = FAIRequestID::InvalidRequest;
	float CurrentMinAttackStartDistance = 0.f;
	FVector CurrentStrafeGoal = FVector::ZeroVector;
};
