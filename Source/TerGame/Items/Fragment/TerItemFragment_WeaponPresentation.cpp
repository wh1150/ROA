// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_WeaponPresentation.h"

#include "TransformMotion/Effect/TerPresentationTransitionEffect.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_WeaponPresentation)

#define LOCTEXT_NAMESPACE "TerItemFragment_WeaponPresentation"

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_WeaponPresentation::ValidateFragment(
	const UTerItemDefinition& OwnerDefinition,
	FDataValidationContext& Context) const
{
	(void)OwnerDefinition;
	if (PresentationActorClass.IsNull())
	{
		Context.AddError(LOCTEXT("MissingPresentationActorClass", "WeaponPresentation Fragment PresentationActorClass must be set."));
		return EDataValidationResult::Invalid;
	}

	const int32 TransformDrivers = TransitionEffects.FilterByPredicate([](const UTerPresentationTransitionEffect* Effect)
	{
		return Effect && Effect->DrivesRealTransform();
	}).Num();
	if (TransformDrivers > 1)
	{
		Context.AddWarning(LOCTEXT("MultipleTransformDrivers", "WeaponPresentation TransitionEffects should contain at most one unit that moves the weapon; only the last one takes effect."));
	}

	return EDataValidationResult::Valid;
}
#endif

#undef LOCTEXT_NAMESPACE
