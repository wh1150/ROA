// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/TerItemFragment.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment)

#if WITH_EDITOR
EDataValidationResult UTerItemFragment::ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const
{
	(void)OwnerDefinition;
	(void)Context;
	return EDataValidationResult::Valid;
}
#endif
