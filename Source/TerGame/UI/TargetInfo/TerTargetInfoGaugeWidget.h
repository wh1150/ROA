#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIUserWidget.h"
#include "TerTargetInfoGaugeWidget.generated.h"

class UBorder;
class UProgressBar;
class USizeBox;

// --- 타겟 인포의 공통 게이지. 적 HP, 보스 HP, 부위 아머, 합산 아머가 모두 이 위젯 하나를 쓴다.
// --- 외형 차이는 인스턴스 값으로만 나누고, 값 갱신은 소유 위젯 C++이 직접 호출한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerTargetInfoGaugeWidget : public UTerUIUserWidget
{
    GENERATED_BODY()

public:
    // --- 바 높이(px).
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target Info|Gauge", meta = (ClampMin = "1"))
    float BarHeight = 12.0f;

    // --- 채워진 부분 색.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target Info|Gauge")
    FLinearColor FillColor = FLinearColor(0.053820f, 0.056204f, 0.412543f, 1.0f);

    // --- 배경 테두리 안쪽 여백(px).
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target Info|Gauge")
    FMargin BackgroundPadding = FMargin(1.0f, 0.0f, 1.0f, 0.0f);

    // --- 끄면 부모 슬롯 폭을 그대로 채운다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target Info|Gauge|Width")
    bool bScaleWidthWithMaximum = true;

    // --- 최대치에 비례해 폭을 정한다. 최대치가 Capacity 범위 밖이면 양 끝 폭으로 고정한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target Info|Gauge|Width",
        meta = (EditCondition = "bScaleWidthWithMaximum"))
    FVector2D CapacityRange = FVector2D(100.0, 10000.0);

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target Info|Gauge|Width",
        meta = (EditCondition = "bScaleWidthWithMaximum"))
    FVector2D WidthRange = FVector2D(100.0, 300.0);

    // --- 0~1 비율. 같은 대상에서 0보다 크다가 0이 되면 상위 Glitch Break Box가 깨짐을 재생한다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Gauge")
    void SetGaugePercent(float Percent, bool bAllowBreak = true);

    // --- 최대치에 맞춰 폭을 바꾼다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Gauge")
    void SetGaugeMaximum(float Maximum);

    void SetGaugeWidthRange(FVector2D Range);

    UProgressBar* GetBar() const { return GaugeBar; }

protected:
    virtual void NativePreConstruct() override;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidget), Category = "Target Info|Gauge")
    TObjectPtr<USizeBox> GaugeSize;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidget), Category = "Target Info|Gauge")
    TObjectPtr<UBorder> GaugeBackground;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidget), Category = "Target Info|Gauge")
    TObjectPtr<UProgressBar> GaugeBar;

private:
    TOptional<FVector2D> ActiveWidthRange;
    TOptional<float> LastAppliedWidth;
    float GaugeMaximum = 0.0f;
};
