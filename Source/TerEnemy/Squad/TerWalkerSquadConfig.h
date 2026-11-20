#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerWalkerSquadConfig.generated.h"

// Walker 스쿼드 시스템에서 사용하는 데이터를 지정하는 데이터 에셋. 프로젝트 세팅에서 등록하여 사용함.
UCLASS()
class TERENEMY_API UTerWalkerSquadConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	// Key는 최소 스쿼드 인원, Value는 최대 공격권 수.
	UPROPERTY(EditAnywhere, Category="Melee Squad Attack Token")
	TMap<int32, int32> MaxAttackTokenBySquadSize = {{1, 1}, {5, 2}, {7, 3}, {10, 4}};
};
