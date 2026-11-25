#pragma once

#include "Engine/DeveloperSettings.h"
#include "TerRestCatalogSettings.generated.h"

class UTerRestCatalog;

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Ter Rest Catalog"))
class TERGAME_API UTerRestCatalogSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category="Rest Catalog")
	TSoftObjectPtr<UTerRestCatalog> Catalog;
};
