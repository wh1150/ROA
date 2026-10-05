// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/Strategy/TerTransformTransitionStrategy_Linear.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerTransformTransitionStrategy_Linear)

bool UTerTransformTransitionStrategy_Linear::EvaluateTransform_Implementation(
	const FTerTransformTransitionSample& Sample,
	FTransform& OutTransform) const
{
	const float Progress = FMath::Clamp(Sample.Progress, 0.0f, 1.0f);
	OutTransform.SetLocation(FMath::Lerp(Sample.StartTransform.GetLocation(), Sample.TargetTransform.GetLocation(), Progress));
	OutTransform.SetRotation(FQuat::Slerp(Sample.StartTransform.GetRotation(), Sample.TargetTransform.GetRotation(), Progress));
	OutTransform.SetScale3D(FMath::Lerp(Sample.StartTransform.GetScale3D(), Sample.TargetTransform.GetScale3D(), Progress));
	return true;
}
