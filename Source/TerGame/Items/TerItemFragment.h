// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Items/TerItemRuntimeState.h"
#include "TerItemFragment.generated.h"

class UTerItemDefinition;
class UTerItemInstance;
class FDataValidationContext;
enum class EDataValidationResult : uint8;

UCLASS(Abstract, BlueprintType, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerItemFragment : public UObject
{
	GENERATED_BODY()

public:
	/** Appends supported state types and creation/legacy-save defaults. Default: no state.
	 * Must be deterministic and mutate only OutStates; declaration queries also call this. */
	virtual void GetInitialRuntimeState(TArray<TInstancedStruct<FTerItemRuntimeState>>& OutStates) const;

	/** Called after Definition, stack and final InstanceId are set, before saved state is overlaid.
	 * Overrides call Super first, then customize their declared state through typed accessors.
	 * Mutate only this instance: save Prepare calls this hook without committing live state. */
	virtual void OnInstanceCreated(UTerItemInstance& Instance) const;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const;
#endif
};
