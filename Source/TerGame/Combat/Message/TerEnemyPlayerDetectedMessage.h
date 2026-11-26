#pragma once

#include "CoreMinimal.h"
#include "TerEnemyPlayerDetectedMessage.generated.h"

class AActor;

USTRUCT(BlueprintType)
struct TERGAME_API FTerEnemyPlayerDetectedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<AActor> DiscovererCharacter = nullptr;

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<AActor> TargetPlayer = nullptr;
};
