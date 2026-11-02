// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/Effect/TerPresentationTransitionEffect_Dissolve.h"

#include "Components/MeshComponent.h"
#include "Curves/CurveFloat.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPresentationTransitionEffect_Dissolve)

void UTerPresentationTransitionEffect_Dissolve::StartEffect_Implementation(const FTerPresentationTransitionContext& Context)
{
	TargetMeshes.Reset();
	for (UMeshComponent* Mesh : Context.Meshes)
	{
		if (Mesh)
		{
			TargetMeshes.Add(Mesh);
		}
	}

	StartVisibility = FMath::Clamp(Context.InitialVisibility, 0.0f, 1.0f);
	EndVisibility = GetEffectTarget() == ETerPresentationEffectTarget::Real ? 1.0f : 0.0f;
	ChangeDuration = Duration * FMath::Abs(EndVisibility - StartVisibility);
	ElapsedTime = 0.0f;
	if (!DirectionParameterName.IsNone())
	{
		for (const TWeakObjectPtr<UMeshComponent>& WeakMesh : TargetMeshes)
		{
			if (UMeshComponent* Mesh = WeakMesh.Get())
			{
				if (DirectionParameterType == ETerDissolveDirectionParameterType::Scalar)
				{
					Mesh->SetScalarParameterValueOnMaterials(DirectionParameterName, DirectionScalarValue);
				}
				else
				{
					Mesh->SetVectorParameterValueOnMaterials(
						DirectionParameterName,
						FVector(DirectionVectorValue.R, DirectionVectorValue.G, DirectionVectorValue.B));
				}
			}
		}
	}
	ApplyVisibility(StartVisibility);
}

bool UTerPresentationTransitionEffect_Dissolve::TickEffect_Implementation(const float DeltaTime)
{
	ElapsedTime += FMath::Max(DeltaTime, 0.0f);
	const float ChangeTime = ElapsedTime - Delay;
	if (ChangeTime < 0.0f)
	{
		return false;
	}

	const float Alpha = ChangeDuration > 0.0f ? FMath::Clamp(ChangeTime / ChangeDuration, 0.0f, 1.0f) : 1.0f;
	const float Progress = Curve ? FMath::Clamp(Curve->GetFloatValue(Alpha), 0.0f, 1.0f) : Alpha;
	ApplyVisibility(Alpha >= 1.0f ? EndVisibility : FMath::Lerp(StartVisibility, EndVisibility, Progress));
	return Alpha >= 1.0f;
}

void UTerPresentationTransitionEffect_Dissolve::StopEffect_Implementation(const ETerPresentationEffectStopReason Reason)
{
	// However the transition ends, the real weapon must not stay dissolved.
	if (GetEffectTarget() == ETerPresentationEffectTarget::Real)
	{
		ApplyVisibility(1.0f);
	}
	else if (Reason == ETerPresentationEffectStopReason::Completed)
	{
		ApplyVisibility(0.0f);
	}
	TargetMeshes.Reset();
}

void UTerPresentationTransitionEffect_Dissolve::ApplyVisibility(const float Visibility)
{
	CurrentVisibility = Visibility;
	if (ParameterName.IsNone())
	{
		return;
	}

	const float ParameterValue = FMath::Lerp(HiddenValue, VisibleValue, Visibility);
	for (const TWeakObjectPtr<UMeshComponent>& WeakMesh : TargetMeshes)
	{
		if (UMeshComponent* Mesh = WeakMesh.Get())
		{
			Mesh->SetScalarParameterValueOnMaterials(ParameterName, ParameterValue);
		}
	}
}
