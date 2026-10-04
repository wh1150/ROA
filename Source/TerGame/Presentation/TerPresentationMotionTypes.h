// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TerPresentationMotionTypes.generated.h"

/** Generic positional follow tuning shared by presentation consumers. */
USTRUCT(BlueprintType)
struct FTerTransformFollowSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Follow", meta=(ClampMin="0.0"))
	float InterpolationSpeed = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Follow", meta=(ClampMin="0.0"))
	float AcceptanceRadius = 1.0f;
};

/** Generic world-Z sine motion tuning shared by presentation consumers. */
USTRUCT(BlueprintType)
struct FTerFloatingMotionSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Floating")
	float Amplitude = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Floating", meta=(ClampMin="0.0"))
	float FrequencyHz = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Floating")
	float PhaseOffsetDegrees = 0.0f;
};
