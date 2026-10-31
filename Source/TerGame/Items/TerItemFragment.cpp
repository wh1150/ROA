// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/TerItemFragment.h"
#include "Items/TerItemInstance.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment)

void UTerItemFragment::GetProvidedActions(FGameplayTagContainer& OutActions) const
{
}

void UTerItemFragment::GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows, const FTerItemInfoContext& Context) const
{
}

void UTerItemFragment::GetInitialRuntimeState(TArray<TInstancedStruct<FTerItemRuntimeState>>& OutStates) const
{
	(void)OutStates;
}

void UTerItemFragment::OnInstanceCreated(UTerItemInstance& Instance) const
{
	TArray<TInstancedStruct<FTerItemRuntimeState>> FallbackStates;
	const TArray<TInstancedStruct<FTerItemRuntimeState>>* InitialStates = Instance.InitializingStates;
	if (Instance.InitializingFragment != this || !InitialStates)
	{
		GetInitialRuntimeState(FallbackStates);
		InitialStates = &FallbackStates;
	}
	for (const TInstancedStruct<FTerItemRuntimeState>& State : *InitialStates)
	{
		Instance.AddInitialRuntimeState(State);
	}
}

#if WITH_EDITOR
EDataValidationResult UTerItemFragment::ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const
{
	(void)OwnerDefinition;
	(void)Context;
	return EDataValidationResult::Valid;
}
#endif
