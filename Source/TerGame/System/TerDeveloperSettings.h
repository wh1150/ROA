// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "UObject/PrimaryAssetId.h"
#include "Engine/DeveloperSettings.h"

#include "TerDeveloperSettings.generated.h"

/** Local development overrides that apply only to Play-In-Editor sessions. */
UCLASS(Config=Game, defaultconfig, meta=(DisplayName="Ter Developer Settings"))
class TERGAME_API UTerDeveloperSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Overrides the map's Experience in PIE when valid. */
	UPROPERTY(Config, EditAnywhere, Category="Experience")
	FPrimaryAssetId ExperienceOverride;
};
