// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TerTransformTransitionTypes.generated.h"

class UCurveFloat;

UENUM(BlueprintType)
enum class ETerTransformTransitionState : uint8
{
	Idle,
	Transitioning
};

UENUM(BlueprintType)
enum class ETerTransformTransitionResult : uint8
{
	Completed,
	Cancelled,
	Superseded,
	Failed
};

/** Input supplied to a stateless transform transition strategy. */
USTRUCT(BlueprintType)
struct FTerTransformTransitionSample
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Transition")
	FTransform StartTransform;

	UPROPERTY(BlueprintReadOnly, Category="Transition")
	FTransform TargetTransform;

	UPROPERTY(BlueprintReadOnly, Category="Transition", meta=(ClampMin="0.0", ClampMax="1.0"))
	float Progress = 0.0f;

	/** Monotonic operation revision, available to strategies that need deterministic per-transition variation. */
	UPROPERTY(BlueprintReadOnly, Category="Transition")
	int32 Revision = INDEX_NONE;
};

/** Generic timing data used by transform transition consumers. */
USTRUCT(BlueprintType)
struct FTerTransformTransitionSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition", meta=(ClampMin="0.0"))
	float Duration = 0.25f;

	/** Optional curve that remaps normalized elapsed time before the strategy evaluates a transform. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition")
	TObjectPtr<UCurveFloat> ProgressCurve = nullptr;
};
