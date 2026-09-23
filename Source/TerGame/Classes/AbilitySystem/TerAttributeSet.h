// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "TerAttributeSet.generated.h"

/**
 * Ter-owned base Attribute Set.
 *
 * Concrete gameplay attributes are added by feature-specific sets so the base
 * class does not impose Ter's attribute model on the project.
 */
UCLASS()
class TERGAME_API UTerAttributeSet : public UAttributeSet
{
	GENERATED_BODY()
};
