// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/Effect/TerPresentationTransitionEffect.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPresentationTransitionEffect)

void UTerPresentationTransitionEffect::StartEffect_Implementation(const FTerPresentationTransitionContext& Context)
{
}

bool UTerPresentationTransitionEffect::TickEffect_Implementation(const float DeltaTime)
{
	return true;
}

void UTerPresentationTransitionEffect::StopEffect_Implementation(const ETerPresentationEffectStopReason Reason)
{
}

UWorld* UTerPresentationTransitionEffect::GetWorld() const
{
	// Returning null for the CDO lets Blueprint subclasses use world-context nodes.
	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		return nullptr;
	}
	const UObject* Outer = GetOuter();
	return Outer ? Outer->GetWorld() : nullptr;
}
