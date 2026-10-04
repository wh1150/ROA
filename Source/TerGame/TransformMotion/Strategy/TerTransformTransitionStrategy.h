// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TransformMotion/TerTransformTransitionTypes.h"
#include "TerTransformTransitionStrategy.generated.h"

/** Algorithm for evaluating a transform transition without owning its progress or lifecycle. */
UCLASS(Abstract, BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerTransformTransitionStrategy : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|TransformMotion|Transition")
	bool EvaluateTransform(const FTerTransformTransitionSample& Sample, FTransform& OutTransform) const;
};
