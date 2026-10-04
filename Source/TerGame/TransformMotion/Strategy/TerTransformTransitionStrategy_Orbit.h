// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TransformMotion/Strategy/TerTransformTransitionStrategy.h"
#include "TerTransformTransitionStrategy_Orbit.generated.h"

UENUM(BlueprintType)
enum class ETerTransformOrbitDirection : uint8
{
	Clockwise,
	CounterClockwise
};

/** Evaluates an endpoint-relative arc with optional deterministic, endpoint-safe noise. */
UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerTransformTransitionStrategy_Orbit : public UTerTransformTransitionStrategy
{
	GENERATED_BODY()

public:
	/** Direction viewed along the negative OrbitAxis toward the transition path. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbit")
	ETerTransformOrbitDirection Direction = ETerTransformOrbitDirection::Clockwise;

	/** Maximum sideways displacement at the middle of the transition. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbit", meta=(ClampMin="0.0"))
	float OrbitRadius = 100.0f;

	/** Maximum displacement along OrbitAxis at the middle of the transition. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbit")
	float HeightOffset = 30.0f;

	/** World-space axis used to construct the orbit plane. Falls back to world Z when zero. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbit")
	FVector OrbitAxis = FVector::UpVector;

	/** Noise amplitudes along travel, sideways, and orbit-axis directions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbit|Noise")
	FVector NoiseAmplitude = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbit|Noise", meta=(ClampMin="0.0"))
	float NoiseFrequency = 2.0f;

	/** Combined with the transition revision so consecutive transitions have reproducible variation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Orbit|Noise")
	int32 NoiseSeed = 1337;

	virtual bool EvaluateTransform_Implementation(
		const FTerTransformTransitionSample& Sample,
		FTransform& OutTransform) const override;
};
