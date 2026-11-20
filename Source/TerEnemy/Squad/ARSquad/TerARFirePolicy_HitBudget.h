#pragma once

#include "CoreMinimal.h"
#include "TerARFirePolicy.h"
#include "TerARFirePolicy_HitBudget.generated.h"

// C) 30초마다 최소/최대 명중 횟수를 지정하여 명중률을 유동적으로 조절한다.
UCLASS(meta = (DisplayName = "C: Hit Budget"))
class TERENEMY_API UTerARFirePolicy_HitBudget : public UTerARFirePolicy
{
	GENERATED_BODY()
	
public:
	
};
