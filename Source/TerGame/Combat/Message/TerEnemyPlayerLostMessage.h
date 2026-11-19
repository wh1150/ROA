#pragma once

#include "CoreMinimal.h"
#include "TerEnemyPlayerLostMessage.generated.h"

class AActor;

USTRUCT(BlueprintType)
struct TERGAME_API FTerEnemyPlayerLostMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<AActor> Instigator = nullptr;

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<AActor> TargetPlayer = nullptr;
};
