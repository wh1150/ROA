#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TerWalkerSquadSettings.generated.h"

class UTerWalkerSquadConfig;

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Ter Walker Squad"))
class TERENEMY_API UTerWalkerSquadSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, Category="Squad")
	TSoftObjectPtr<UTerWalkerSquadConfig> SquadConfig;
};