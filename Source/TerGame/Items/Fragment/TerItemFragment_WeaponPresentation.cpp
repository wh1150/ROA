// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_WeaponPresentation.h"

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

	return EDataValidationResult::Valid;
}
#endif

#undef LOCTEXT_NAMESPACE
