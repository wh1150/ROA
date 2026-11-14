// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "TerWalkerAIController.h"
#include "TerAssaultRifleWalkerAIController.generated.h"

class ATerAssaultRifleWalkerCharacter;

UCLASS()
class TERENEMY_API ATerAssaultRifleWalkerAIController : public ATerWalkerAIController {
	GENERATED_BODY()

public:
	ATerAssaultRifleWalkerAIController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void CancelCombatMovement() override;
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;
	
	ATerAssaultRifleWalkerCharacter* GetAssaultRifleWalkerCharacter() const;
	bool StartMoveToAttackPosition();
	void StopMoveToAttackPosition();
	bool StartAttackStrafe();
	bool IsAimBlockedByWorld(const FVector& Start, const FVector& End, const ATerAssaultRifleWalkerCharacter& Enemy, const ATerCharacter& Player) const;
	bool IsMovingToAttackPosition() const { return MoveToAttackPositionRequestID.IsValid(); }
	
protected:
	virtual void HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;
	
private:
	bool CanStartCombatMovement() const;
	bool StartMoveToPlayer();
	bool TryFinishMoveToAttackPosition();
	void CheckAttackPositionSight();
	bool RequestAttackStrafeMove();
	void CheckAttackStrafeSight();
	
	bool bAttackStrafing = false;
	double StrafeDistance = 500.0;
	FTimerHandle AttackPositionSightTimerHandle;
	FTimerHandle AttackStrafeSightTimerHandle;
	FAIRequestID AttackStrafeRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID MoveToAttackPositionRequestID = FAIRequestID::InvalidRequest;
};
