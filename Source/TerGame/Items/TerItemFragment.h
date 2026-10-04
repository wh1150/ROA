// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "TerItemFragment.generated.h"

class UTerItemDefinition;
class FDataValidationContext;
enum class EDataValidationResult : uint8;

UCLASS(Abstract, BlueprintType, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerItemFragment : public UObject
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const;
#endif
};
