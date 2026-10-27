#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TerPotionWidget.generated.h"

class UDynamicEntryBox;

// --- BP의 Dynamic Entry Box에 실제 수량만 반영한다. 엔트리 외형·배치·머테리얼은 BP 소유다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerPotionWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // --- 남은 사용 횟수에 맞춰 엔트리 수만 증감한다. QuickBar ViewModel의 View Binding 목적지다.
    UFUNCTION(BlueprintCallable, Category="Potion")
    void SetPotionCount(int32 Count);

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    // --- 생성 블링크 전체 시간(초). 0이면 즉시 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Potion|Blink", meta=(ClampMin="0"))
    float AppearBlinkDuration = 0.3f;

    // --- 소멸 블링크 전체 시간(초). 완료 후 엔트리를 풀에 반환한다. 0이면 즉시 제거한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Potion|Blink", meta=(ClampMin="0"))
    float DisappearBlinkDuration = 0.3f;

    // --- 생성 시 켜짐/꺼짐 반복 횟수다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Potion|Blink", meta=(ClampMin="1"))
    int32 AppearBlinkCount = 3;

    // --- 소멸 시 켜짐/꺼짐 반복 횟수다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Potion|Blink", meta=(ClampMin="1"))
    int32 DisappearBlinkCount = 3;

    // --- BP에서 배치하고 Entry Widget Class를 지정한다. C++은 컨테이너를 생성·재배치하지 않는다.
    UPROPERTY(meta=(BindWidget))
    TObjectPtr<UDynamicEntryBox> PotionEntries;

private:
    struct FEntryBlink
    {
        double StartTime = 0.0;
        float Duration = 0.0f;
        int32 Count = 3;
        bool bRemoving = false;
        bool bStartVisible = false;
    };

    void StartEntryBlink(UUserWidget* Entry, bool bRemoving);
    void UpdateEntryBlinks();

    int32 PotionCount = 0;
    TMap<TWeakObjectPtr<UUserWidget>, FEntryBlink> EntryBlinks;
    FTimerHandle BlinkTimer;
};
