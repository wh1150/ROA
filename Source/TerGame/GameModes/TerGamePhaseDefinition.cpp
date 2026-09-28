// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/TerGamePhaseDefinition.h"

#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGamePhaseDefinition)

#define LOCTEXT_NAMESPACE "TerGamePhaseDefinition"

UTerGamePhaseDefinition::UTerGamePhaseDefinition()
{
}

#if WITH_EDITOR
EDataValidationResult UTerGamePhaseDefinition::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);

	if (!PhaseTag.IsValid())
	{
		Context.AddError(LOCTEXT("MissingPhaseTag", "PhaseTag must be valid."));
		Result = EDataValidationResult::Invalid;
	}

	for (int32 Index = 0; Index < GameplayEffectsToApply.Num(); ++Index)
	{
		if (!GameplayEffectsToApply[Index])
		{
			Context.AddError(FText::Format(LOCTEXT("NullGameplayEffect", "Null GameplayEffect at index {0}."), FText::AsNumber(Index)));
			Result = EDataValidationResult::Invalid;
		}
	}

	for (int32 Index = 0; Index < GameplayAbilitiesToGrant.Num(); ++Index)
	{
		if (!GameplayAbilitiesToGrant[Index].Ability)
		{
			Context.AddError(FText::Format(LOCTEXT("NullGameplayAbility", "Null GameplayAbility at index {0}."), FText::AsNumber(Index)));
			Result = EDataValidationResult::Invalid;
		}
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
