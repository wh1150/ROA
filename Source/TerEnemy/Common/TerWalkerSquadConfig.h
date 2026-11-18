#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerWalkerSquadConfig.generated.h"

UCLASS()
class TERENEMY_API UTerWalkerSquadConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	// Key는 최소 스쿼드 인원, Value는 최대 공격권 수.
	UPROPERTY(EditAnywhere, Category="Attack Permission")
	TMap<int32, int32> MaxAttackPermissionsBySquadSize = {{1, 1}, {5, 2}, {7, 3}, {10, 4}};
};