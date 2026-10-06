// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "UObject/Interface.h"

#include "TerCompanionInterestSource.generated.h"

class ATerCompanion;

/** Implement on treasure chests and other actors a companion is allowed to notice. */
UINTERFACE(BlueprintType)
class TERGAME_API UTerCompanionInterestSource : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API ITerCompanionInterestSource
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Companion")
	FVector GetCompanionInterestLocation(const ATerCompanion* Companion) const;
};
