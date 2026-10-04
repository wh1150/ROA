// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TransformMotion/TerTransformTransitionTypes.h"
#include "TerTransformTransitionStrategy.generated.h"

/** Stateless algorithm for evaluating an in-progress transform transition. */
UCLASS(Abstract, BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerTransformTransitionStrategy : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|TransformMotion|Transition")
	bool EvaluateTransform(const FTerTransformTransitionSample& Sample, FTransform& OutTransform) const;
};
