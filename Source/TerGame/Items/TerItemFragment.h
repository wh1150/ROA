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
	/** Declares the supported state types and their creation/legacy-save defaults. */
	UPROPERTY(EditDefaultsOnly, Category="Item|RuntimeState", meta=(ExcludeBaseStruct))
	TArray<TInstancedStruct<FTerItemRuntimeState>> InitialRuntimeState;

	/** Called after Definition, stack and final InstanceId are set, before saved state is overlaid.
	 * Overrides call Super first, then customize their declared state through typed accessors.
	 * Mutate only this instance: save Prepare calls this hook without committing live state. */
	virtual void OnInstanceCreated(UTerItemInstance& Instance) const;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const;
#endif
};
