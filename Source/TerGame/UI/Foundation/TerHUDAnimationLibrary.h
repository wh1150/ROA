#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerHUDAnimationLibrary.generated.h"

// --- HUD 표시 애니메이션이 게임 월드와 같은 시간으로 진행하도록 한다. 메뉴에는 적용하지 않는다.
UCLASS()
class TERGAME_API UTerHUDAnimationLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    // --- 월드 DeltaSeconds(초). 일시정지·월드 없음 상태에서는 0이며 게임 시간 배율을 따른다.
    UFUNCTION(BlueprintPure, Category = "HUD|Animation", meta = (WorldContext = "WorldContextObject"))
    static float GetHUDDeltaSeconds(const UObject* WorldContextObject);
};
