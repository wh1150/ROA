// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameFramework/PawnMovementComponent.h"

#include "TerCompanionMovementComponent.generated.h"

/** Simple collision-aware flying movement used by the placeholder companion robots. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCompanionMovementComponent : public UPawnMovementComponent
{
	GENERATED_BODY()

public:
	UTerCompanionMovementComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual float GetMaxSpeed() const override { return MaxSpeed; }
	virtual void StopMovementImmediately() override;

	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Movement")
	void SetMoveGoal(const FVector& NewMoveGoal);

	/** Follow-only braking; an optional acceleration limit preserves momentum during the gentle return. */
	void SetSoftMoveGoal(const FVector& NewMoveGoal, float SlowdownDistance, float AccelerationLimit = -1.0f);

	/** Immediate full-speed repositioning; collision and the no-overshoot limit still apply. */
	void SetBurstMoveGoal(const FVector& NewMoveGoal);

	/** Brakes toward the exact waypoint; the final short gap is completed with a collision sweep. */
	void SetPreciseMoveGoal(const FVector& NewMoveGoal, float FinalApproachDistance);

	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Movement")
	void ClearMoveGoal();

	UFUNCTION(BlueprintPure, Category="Ter|Companion|Movement")
	bool HasMoveGoal() const { return bHasMoveGoal; }

	float GetBlockedMoveSeconds() const { return BlockedMoveSeconds; }
	void ResetBlockedMoveTime() { BlockedMoveSeconds = 0.0f; }

	UFUNCTION(BlueprintPure, Category="Ter|Companion|Movement")
	bool IsAtMoveGoal() const;

	/** Shared arrival check, including a small numerical tolerance at the radius boundary. */
	bool IsAtLocation(const FVector& Location, float AcceptanceRadius) const;

	/** Exact cover arrival, with only a tiny floating-point tolerance (0.001 cm). */
	bool IsAtPreciseLocation(const FVector& Location) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="0.0"))
	float MaxSpeed = 400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="0.0"))
	float Acceleration = 650.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="0.0"))
	float Deceleration = 850.0f;

	/** Normal movement slows within this distance of the arrival radius. Short ranges enforce stronger braking. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="1.0", Units="cm"))
	float BrakingDistance = 250.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="0.0"))
	float ArrivalRadius = 35.0f;

private:
	float BlockedMoveSeconds = 0.0f;
	double LastMovementSampleAt = -1.0;
	float PreciseFinalApproachDistance = -1.0f;
	FVector MoveGoal = FVector::ZeroVector;
	bool bHasMoveGoal = false;
	bool bBurstMoveGoal = false;
	bool bSoftMoveGoal = false;
	float SoftBrakingDistance = 250.0f;
	float SoftAccelerationLimit = -1.0f;
};
