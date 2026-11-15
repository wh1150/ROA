#pragma once

#include "Engine/DeveloperSettings.h"
#include "TerObjectiveSettings.generated.h"

class UDataTable;

/** Runtime content configuration; unlike TerDeveloperSettings, this also applies outside PIE. */
UCLASS(Config=Game, defaultconfig, meta=(DisplayName="Ter Objectives"))
class TERGAME_API UTerObjectiveSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category="Objectives", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerObjectiveRow"))
	TSoftObjectPtr<UDataTable> ObjectiveTable;
};
