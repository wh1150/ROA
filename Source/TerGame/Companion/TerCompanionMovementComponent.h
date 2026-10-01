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

	/** Brakes before a fixed cover waypoint and stops inside its smaller acceptance radius. */
	void SetPreciseMoveGoal(const FVector& NewMoveGoal, float AcceptanceRadius);

	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Movement")
	void ClearMoveGoal();

	UFUNCTION(BlueprintPure, Category="Ter|Companion|Movement")
	bool HasMoveGoal() const { return bHasMoveGoal; }

	UFUNCTION(BlueprintPure, Category="Ter|Companion|Movement")
	bool IsAtMoveGoal() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="0.0"))
	float MaxSpeed = 400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="0.0"))
	float Acceleration = 650.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="0.0"))
	float Deceleration = 850.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="0.0"))
	float ArrivalRadius = 35.0f;

private:
	float PreciseArrivalRadius = -1.0f;
	FVector MoveGoal = FVector::ZeroVector;
	bool bHasMoveGoal = false;
};
