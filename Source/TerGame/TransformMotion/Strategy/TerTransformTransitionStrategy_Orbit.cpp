// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/Strategy/TerTransformTransitionStrategy_Orbit.h"

#include "Math/RandomStream.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerTransformTransitionStrategy_Orbit)

bool UTerTransformTransitionStrategy_Orbit::EvaluateTransform_Implementation(
	const FTerTransformTransitionSample& Sample,
	FTransform& OutTransform) const
{
	const float Progress = FMath::Clamp(Sample.Progress, 0.0f, 1.0f);
	const FVector StartLocation = Sample.StartTransform.GetLocation();
	const FVector TargetLocation = Sample.TargetTransform.GetLocation();
	const FVector Delta = TargetLocation - StartLocation;

	FVector UpAxis = OrbitAxis.GetSafeNormal();
	if (UpAxis.IsNearlyZero())
	{
		UpAxis = FVector::UpVector;
	}

	FVector TravelAxis = Delta.GetSafeNormal();
	if (TravelAxis.IsNearlyZero())
	{
		TravelAxis = FVector::ForwardVector;
	}

	FVector SideAxis = FVector::CrossProduct(UpAxis, TravelAxis).GetSafeNormal();
	if (SideAxis.IsNearlyZero())
	{
		FVector SecondaryAxis;
		TravelAxis.FindBestAxisVectors(SideAxis, SecondaryAxis);
		UpAxis = SecondaryAxis;
	}

	const float EndpointEnvelope = FMath::Sin(UE_PI * Progress);
	const float DirectionSign = Direction == ETerTransformOrbitDirection::Clockwise ? -1.0f : 1.0f;
	FVector Location = FMath::Lerp(StartLocation, TargetLocation, Progress);
	Location += SideAxis * OrbitRadius * DirectionSign * EndpointEnvelope;
	Location += UpAxis * HeightOffset * EndpointEnvelope;

	if (!NoiseAmplitude.IsNearlyZero() && NoiseFrequency > 0.0f)
	{
		const uint32 CombinedSeed = HashCombine(GetTypeHash(NoiseSeed), GetTypeHash(Sample.Revision));
		FRandomStream RandomStream(static_cast<int32>(CombinedSeed));
		const float BasePhase = Progress * UE_TWO_PI * NoiseFrequency;
		const float TravelNoise = FMath::Sin(BasePhase + RandomStream.FRandRange(0.0f, UE_TWO_PI));
		const float SideNoise = FMath::Sin(BasePhase + RandomStream.FRandRange(0.0f, UE_TWO_PI));
		const float HeightNoise = FMath::Sin(BasePhase + RandomStream.FRandRange(0.0f, UE_TWO_PI));
		Location += EndpointEnvelope * (
			TravelAxis * NoiseAmplitude.X * TravelNoise +
			SideAxis * NoiseAmplitude.Y * SideNoise +
			UpAxis * NoiseAmplitude.Z * HeightNoise);
	}

	OutTransform.SetLocation(Location);
	OutTransform.SetRotation(FQuat::Slerp(
		Sample.StartTransform.GetRotation(),
		Sample.TargetTransform.GetRotation(),
		Progress));
	OutTransform.SetScale3D(FMath::Lerp(
		Sample.StartTransform.GetScale3D(),
		Sample.TargetTransform.GetScale3D(),
		Progress));
	return true;
}
