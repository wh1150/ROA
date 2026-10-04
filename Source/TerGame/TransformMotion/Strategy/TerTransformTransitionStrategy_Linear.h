// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TransformMotion/Strategy/TerTransformTransitionStrategy.h"
#include "TerTransformTransitionStrategy_Linear.generated.h"

/** Interpolates directly between the supplied world transforms. */
UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerTransformTransitionStrategy_Linear : public UTerTransformTransitionStrategy
{
	GENERATED_BODY()

public:
	virtual bool EvaluateTransform_Implementation(
		const FTerTransformTransitionSample& Sample,
		FTransform& OutTransform) const override;
};
