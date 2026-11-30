// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DecalActor.h"
#include "TerDecalActor.generated.h"

class UTerDecalComponent;

/** A Decal Actor whose decal is a UTerDecalComponent (graffiti switch and texture offset). Everything else is the engine actor. */
UCLASS(meta = (DisplayName = "Ter Decal Actor"))
class TERGAME_API ATerDecalActor : public ADecalActor
{
	GENERATED_BODY()

public:
	ATerDecalActor(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintPure, Category = "Decal|Ter")
	UTerDecalComponent* GetTerDecal() const;
};
