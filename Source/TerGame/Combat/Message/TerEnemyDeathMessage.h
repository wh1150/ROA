#pragma once

#include "CoreMinimal.h"
#include "TerEnemyDeathMessage.generated.h"

class AActor;

USTRUCT(BlueprintType)
struct TERGAME_API FTerEnemyDeathMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<AActor> Instigator = nullptr;
	
	UPROPERTY(BlueprintReadOnly)
	float NUX = 0.f;
};
