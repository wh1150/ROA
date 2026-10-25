// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_Pickup.h"

#include "Items/TerItemTags.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_Pickup)

#define LOCTEXT_NAMESPACE "TerItemFragment_Pickup"

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_Pickup::ValidateFragment(
	const UTerItemDefinition& OwnerDefinition,
	FDataValidationContext& Context) const
{
	(void)OwnerDefinition;
	EDataValidationResult Result = EDataValidationResult::Valid;
	if (WorldMesh.IsNull())
	{
		Context.AddError(LOCTEXT("MissingWorldMesh", "Pickup Fragment WorldMesh must be set."));
		Result = EDataValidationResult::Invalid;
	}

	if (WorldScale.X <= 0.0f || WorldScale.Y <= 0.0f || WorldScale.Z <= 0.0f)
	{
		Context.AddError(LOCTEXT("InvalidWorldScale", "Pickup Fragment WorldScale components must be positive."));
		Result = EDataValidationResult::Invalid;
	}

	if (MontagePolicy == ETerPickupMontagePolicy::Override && !MontageOverride)
	{
		Context.AddError(LOCTEXT("MissingMontageOverride", "Pickup Fragment MontageOverride must be set when MontagePolicy is Override."));
		Result = EDataValidationResult::Invalid;
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE

void UTerItemFragment_Pickup::GetProvidedActions(FGameplayTagContainer& OutActions) const
{
	Super::GetProvidedActions(OutActions);
	OutActions.AddTag(TerItemTags::Action_UI_Drop);
}
