// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/SceneComponent.h"
#include "TerCompanionInterestComponent.generated.h"

/** Attach to an actor to make it a companion interest source; its transform defines the interest point. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCompanionInterestComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UTerCompanionInterestComponent();

	UFUNCTION(BlueprintPure, Category="Ter|Companion|Interest")
	FVector GetCompanionInterestLocation() const { return GetComponentLocation(); }
};
