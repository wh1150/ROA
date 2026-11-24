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
	// 플레이어가 가려졌을 때 플레이어 주변에서 시야가 트이고 다른 개체의 목적지와 각도가 갈라지는 위치로 우회한다.
	bool StartFlankMove(const FVector& AimLocation, double MuzzleHeight);
	// Goal 로 이동하며 0.1초마다 공격 가능 여부를 확인한다. 추격과 우회 공통.
	bool StartApproachMove(const FVector& Goal);
	bool TryFinishMoveToAttackPosition();
	void CheckAttackPositionSight();
	// 플레이어가 보일 때 공격 전에 위치를 옮길지. 거리, 다른 Walker와의 간격, 연속 정지 공격 횟수, 확률로 정한다.
	bool ShouldRepositionBeforeAttack() const;
	// 공격 위치 이동 중 일정 시간 거의 못 움직이면 막힌 것으로 보고 그 자리에서 공격하거나 이동을 다시 고른다.
	void BeginAttackMoveStuckCheck();
	void CheckAttackMoveStuck();
	bool RequestAttackStrafeMove();
	// 목적지까지의 이동 경로를 따라 총구 높이에서 플레이어가 계속 보이는지. 이동 중 벽 뒤로 넘어가는 후보를 거른다.
	bool IsMovePathVisible(const FVector& Destination, const FVector& AimLocation, double MuzzleHeight) const;
	void CheckAttackStrafeSight();
	
	bool bAttackStrafing = false;
	// 분산 우회 이동 중인지. 우회 중에는 플레이어와 최소 거리 이상일 때만 이동을 끝낸다.
	bool bFlankMoving = false;
	double StrafeDistance = 500.0;
	// Strafe 중 플레이어가 계속 가려지기 시작한 시각. 보이는 동안은 음수.
	double AttackStrafeBlockedStartTime = -1.0;
	// 위치 이동 없이 연속으로 시작한 공격 수
	int32 ConsecutiveStationaryAttacks = 0;
	FTimerHandle AttackMoveStuckTimerHandle;
	FVector AttackMoveProgressLocation = FVector::ZeroVector;
	double AttackMoveProgressTime = 0.0;
	FTimerHandle AttackPositionSightTimerHandle;
	FTimerHandle AttackStrafeSightTimerHandle;
	FAIRequestID AttackStrafeRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID MoveToAttackPositionRequestID = FAIRequestID::InvalidRequest;
};
