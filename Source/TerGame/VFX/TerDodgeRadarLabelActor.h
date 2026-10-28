#pragma once

#include "GameFramework/Actor.h"
#include "TerDodgeRadarLabelActor.generated.h"

class UTextRenderComponent;

// --- 월드 텍스트의 외형/컴포넌트는 자식 BP가 구성한다. 네이티브는 표시할 거리만 전달한다.
UCLASS(Blueprintable)
class TERGAME_API ATerDodgeRadarLabelActor : public AActor
{
    GENERATED_BODY()

public:
    ATerDodgeRadarLabelActor();

    // --- BP에 배치된 Text Render의 문자열만 갱신한다. 폰트·크기·색·정렬은 덮어쓰지 않는다.
    UFUNCTION(BlueprintCallable, Category="Dodge Radar")
    void SetDistanceText(const FText& InText);

private:
    TWeakObjectPtr<UTextRenderComponent> DistanceText;
};
