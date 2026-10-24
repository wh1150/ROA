#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TerSightHeightPolicy.generated.h"

class ACharacter;

UINTERFACE(MinimalAPI)
class UTerSightHeightPolicy : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API ITerSightHeightPolicy
{
	GENERATED_BODY()

public:
	// Walker와 플레이어가 높이 차 있을 때 시야 처리를 위함.
	virtual bool IsTargetWithinSightHeight(const ACharacter* Target) const = 0;
};