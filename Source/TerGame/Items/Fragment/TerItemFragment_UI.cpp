// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_UI.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_UI)

#define LOCTEXT_NAMESPACE "TerItemFragment_UI"

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_UI::ValidateFragment(
	const UTerItemDefinition& OwnerDefinition,
	FDataValidationContext& Context) const
{
	(void)OwnerDefinition;
	if (Icon.IsNull())
	{
		Context.AddError(LOCTEXT("MissingIcon", "UI Fragment Icon must be set."));
		return EDataValidationResult::Invalid;
	}

	return EDataValidationResult::Valid;
}
#endif

#undef LOCTEXT_NAMESPACE
