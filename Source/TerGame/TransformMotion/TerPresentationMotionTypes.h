// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TerPresentationMotionTypes.generated.h"

/**
 * Keeps a follower away from solid things its avoidance shape comes near. Not a physics simulation: within twice the
 * margin the follow pull may no longer carry the follower further in, and within the margin it is pushed outward with
 * an acceleration that grows with the depth.
 */
USTRUCT(BlueprintType)
struct FTerFollowAvoidanceSettings
{
	GENERATED_BODY()

	/** Requires an avoidance shape from the consumer (for weapons, the presentation actor's AvoidanceShape). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Avoidance")
	bool bEnabled = false;

	/** Distance (cm) kept from obstacles. The follower rests between one and two margins away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Avoidance", meta=(ClampMin="0.0"))
	float Margin = 10.0f;

	/** Push acceleration (cm/s^2) per cm closer than the margin, so the push grows the closer the follower gets. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Avoidance", meta=(ClampMin="0.0"))
	float Stiffness = 800.0f;

	/** Rate (1/s) at which push velocity fades, which keeps the follower from bouncing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Avoidance", meta=(ClampMin="0.0"))
	float Damping = 10.0f;

	/** Push speed limit (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Avoidance", meta=(ClampMin="0.0"))
	float MaxSpeed = 600.0f;

	/** Also keeps away from world geometry (walls, floors). Off: characters only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Avoidance")
	bool bIncludeWorld = true;

	/** Seconds the follower may stay squeezed or blocked before it teleports to its target. 0 never. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Avoidance", meta=(ClampMin="0.0"))
	float StuckTeleportTime = 0.75f;
};

/** Generic positional follow tuning shared by presentation consumers. */
USTRUCT(BlueprintType)
struct FTerTransformFollowSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Follow", meta=(ClampMin="0.0"))
	float InterpolationSpeed = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Follow", meta=(ClampMin="0.0"))
	float AcceptanceRadius = 1.0f;

	/** Jumps straight to the target when farther than this (cm). 0 never. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Follow", meta=(ClampMin="0.0"))
	float TeleportDistance = 400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Follow")
	FTerFollowAvoidanceSettings Avoidance;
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
