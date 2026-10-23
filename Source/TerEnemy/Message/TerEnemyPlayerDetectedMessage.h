#pragma once

#include "GameplayTagContainer.h"
#include "TerEnemyPlayerDetectedMessage.generated.h"

class AActor;

USTRUCT(BlueprintType)
struct TERENEMY_API FTerEnemyPlayerDetectedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<AActor> DiscovererCharacter = nullptr;
};
