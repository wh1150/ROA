// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerItemDefinition.generated.h"

class UTerItemFragment;

UCLASS(BlueprintType, Const, NotBlueprintable)
class TERGAME_API UTerItemDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item")
	FGameplayTag ItemCategory;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Instanced, Category="Item")
	TArray<TObjectPtr<UTerItemFragment>> Fragments;
};
