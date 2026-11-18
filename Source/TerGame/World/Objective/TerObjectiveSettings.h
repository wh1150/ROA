#pragma once

#include "Engine/DeveloperSettings.h"
#include "Engine/DataTable.h"
#include "TerObjectiveSettings.generated.h"

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Ter Objectives"))
class TERGAME_API UTerObjectiveSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category="Objectives", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerObjectiveRow"))
	TSoftObjectPtr<UDataTable> ObjectiveTable;
};
