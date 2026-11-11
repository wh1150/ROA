// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "TerWalkerAIController.h"
#include "TerRifleWalkerAIController.generated.h"

class ATerRifleWalkerCharacter;

UCLASS()
class TERENEMY_API ATerRifleWalkerAIController : public ATerWalkerAIController {
	GENERATED_BODY()

public:
	ATerRifleWalkerAIController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void CancelCombatMovement() override;
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;
	
	ATerRifleWalkerCharacter* GetRifleEnemy() const;
	bool StartMoveToAttackPosition();
	void StopMoveToAttackPosition();
	bool StartAttackStrafe();
	bool StartAimReposition();
	bool IsAimBlockedByWorld(const FVector& Start, const FVector& End, const ATerRifleWalkerCharacter& Enemy, const ATerCharacter& Player) const;
	
protected:
	virtual void HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;
	
private:
	bool CanStartCombatMovement() const;
	bool StartAttackPositionApproach();
	bool TryFinishMoveToAttackPosition();
	void CheckAttackPositionSight();
	FPathFollowingRequestResult MoveTowardsPlayerPosition();
	bool RequestAttackStrafeMove();
	bool bAttackStrafing = false;
	FTimerHandle AttackPositionSightTimerHandle;
	FAIRequestID AttackStrafeRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID MoveToAttackPositionRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID AimRepositionRequestID = FAIRequestID::InvalidRequest;
};
