#pragma once

#include "Engine/DeveloperSettings.h"
#include "TerItemGradeSettings.generated.h"

class UTerItemGradeStyleSet;

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Ter Item Grade"))
class TERGAME_API UTerItemGradeSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category="Item Grade")
	TSoftObjectPtr<UTerItemGradeStyleSet> StyleSet;
};
