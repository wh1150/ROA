// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/Strategy/TerTransformTransitionStrategy_Spline.h"

#include "Components/SplineComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerTransformTransitionStrategy_Spline)

bool UTerTransformTransitionStrategy_Spline::SetSplineComponent(USplineComponent* InSplineComponent)
{
	SplineComponent = InSplineComponent;
	return IsValid(InSplineComponent);
}

USplineComponent* UTerTransformTransitionStrategy_Spline::GetSplineComponent() const
{
	return SplineComponent.Get();
}

void UTerTransformTransitionStrategy_Spline::SetReverse(const bool bInReverse)
{
	bReverse = bInReverse;
}

bool UTerTransformTransitionStrategy_Spline::IsReverse() const
{
	return bReverse;
}

bool UTerTransformTransitionStrategy_Spline::GetStartTransform(FTransform& OutTransform) const
{
	return GetSplineTransformAtDistance(0.0f, OutTransform);
}

bool UTerTransformTransitionStrategy_Spline::GetEndTransform(FTransform& OutTransform) const
{
	const USplineComponent* Spline = SplineComponent.Get();
	return IsValid(Spline) && GetSplineTransformAtDistance(Spline->GetSplineLength(), OutTransform);
}

bool UTerTransformTransitionStrategy_Spline::GetDestinationTransform(FTransform& OutTransform) const
{
	return bReverse ? GetStartTransform(OutTransform) : GetEndTransform(OutTransform);
}

bool UTerTransformTransitionStrategy_Spline::EvaluateTransform_Implementation(
	const FTerTransformTransitionSample& Sample,
	FTransform& OutTransform) const
{
	const USplineComponent* Spline = SplineComponent.Get();
	if (!IsValid(Spline))
	{
		return false;
	}

	const float Progress = FMath::Clamp(Sample.Progress, 0.0f, 1.0f);
	const float PathProgress = bReverse ? 1.0f - Progress : Progress;
	const float Distance = Spline->GetSplineLength() * PathProgress;
	const FTransform SplineTransform = Spline->GetTransformAtDistanceAlongSpline(
		Distance,
		ESplineCoordinateSpace::World,
		bUseSplineScale);

	OutTransform.SetLocation(SplineTransform.GetLocation());
	OutTransform.SetRotation(bUseSplineRotation
		? SplineTransform.GetRotation()
		: FQuat::Slerp(Sample.StartTransform.GetRotation(), Sample.TargetTransform.GetRotation(), Progress));
	OutTransform.SetScale3D(bUseSplineScale
		? SplineTransform.GetScale3D()
		: FMath::Lerp(Sample.StartTransform.GetScale3D(), Sample.TargetTransform.GetScale3D(), Progress));
	return true;
}

bool UTerTransformTransitionStrategy_Spline::GetSplineTransformAtDistance(
	const float Distance,
	FTransform& OutTransform) const
{
	const USplineComponent* Spline = SplineComponent.Get();
	if (!IsValid(Spline))
	{
		OutTransform = FTransform::Identity;
		return false;
	}

	OutTransform = Spline->GetTransformAtDistanceAlongSpline(
		FMath::Clamp(Distance, 0.0f, Spline->GetSplineLength()),
		ESplineCoordinateSpace::World,
		bUseSplineScale);
	return true;
}
