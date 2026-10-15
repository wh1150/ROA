#pragma once

#include "Engine/DataAsset.h"
#include "TerCharacterMovementProfile.generated.h"

class UCurveFloat;
class USoundBase;

USTRUCT(BlueprintType)
struct TERGAME_API FTerDirectionalSpeeds
{
	GENERATED_BODY()

	FTerDirectionalSpeeds() = default;
	FTerDirectionalSpeeds(float InForwardSpeed, float InSideSpeed, float InBackwardSpeed)
		: ForwardSpeed(InForwardSpeed), SideSpeed(InSideSpeed), BackwardSpeed(InBackwardSpeed) {}

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speed", meta=(ClampMin="0.0", Units="cm/s"))
	float ForwardSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speed", meta=(ClampMin="0.0", Units="cm/s"))
	float SideSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speed", meta=(ClampMin="0.0", Units="cm/s"))
	float BackwardSpeed = 0.0f;
};

UCLASS(BlueprintType, Const)
class TERGAME_API UTerCharacterMovementProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	UTerCharacterMovementProfile();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds")
	FTerDirectionalSpeeds WalkSpeeds = FTerDirectionalSpeeds(200.0f, 180.0f, 150.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds")
	FTerDirectionalSpeeds RunSpeeds = FTerDirectionalSpeeds(500.0f, 350.0f, 300.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds")
	FTerDirectionalSpeeds SprintSpeeds = FTerDirectionalSpeeds(700.0f, 700.0f, 700.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds")
	FTerDirectionalSpeeds CrouchSpeeds = FTerDirectionalSpeeds(225.0f, 200.0f, 180.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds")
	TObjectPtr<UCurveFloat> StrafeSpeedMapCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rotation", meta=(ClampMin="0.0", Units="deg/s"))
	float NormalRotationSpeed = 540.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rotation", meta=(ClampMin="0.0", Units="deg/s"))
	float AttackRotationSpeed = 1080.0f;

	/** Input direction change that releases a held camera-relative movement basis. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rotation", meta=(ClampMin="0.0", ClampMax="180.0", Units="deg"))
	float MovementReferenceYawReleaseAngle = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Acceleration", meta=(ClampMin="0.0", Units="cm/s^2"))
	float MaxAcceleration = 800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Acceleration", meta=(Units="cm/s"))
	FVector2D SprintAccelerationSpeedRange = FVector2D(300.0, 700.0);

	/** Acceleration at the lower (X) and upper (Y) speeds of SprintAccelerationSpeedRange. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Acceleration", meta=(Units="cm/s^2"))
	FVector2D SprintAccelerationRange = FVector2D(800.0, 300.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Braking", meta=(ClampMin="0.0", Units="cm/s^2"))
	float BrakingDecelerationWithoutInput = 2000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Braking", meta=(ClampMin="0.0", Units="cm/s^2"))
	float BrakingDecelerationWithInput = 500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Friction", meta=(ClampMin="0.0"))
	float GroundFriction = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Friction", meta=(Units="cm/s"))
	FVector2D SprintFrictionSpeedRange = FVector2D(0.0, 500.0);

	/** Friction at the lower (X) and upper (Y) speeds of SprintFrictionSpeedRange. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Friction")
	FVector2D SprintFrictionRange = FVector2D(5.0, 3.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="1.0", Units="cm/s"))
	float DashSpeed = 1000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="0.01", Units="s"))
	float DashDuration = 0.3f;

	/** Normalized dash progress at which invulnerability begins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="0.0", ClampMax="1.0"))
	float DashInvulnerabilityStartRatio = 0.2f;

	/** Normalized dash progress at which invulnerability ends. End <= Start disables the window. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="0.0", ClampMax="1.0"))
	float DashInvulnerabilityEndRatio = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="1"))
	int32 DashAnimationCount = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="1"))
	int32 DashMaxCharges = 2;

	/** Time to restore one charge. Zero disables the recharge wait. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="0.0", Units="s"))
	float DashRechargeTime = 3.0f;

	/** Speed multiplier over normalized time. A constant value of 1 preserves DashSpeed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash")
	TObjectPtr<UCurveFloat> DashSpeedCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Sound")
	TObjectPtr<USoundBase> DashSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Sound")
	TObjectPtr<USoundBase> JustDodgeSound = nullptr;
};
