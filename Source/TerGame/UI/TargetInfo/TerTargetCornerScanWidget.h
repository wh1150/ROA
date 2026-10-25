#pragma once

#include "CoreMinimal.h"
#include "UI/TargetInfo/TerTargetInfoWidget.h"
#include "TerTargetCornerScanWidget.generated.h"

// --- BP가 배치하는 코너스캔 View. 타겟 HUD가 제공한 영역과 시각으로 배경·모서리·점을 그린다.
UCLASS(Blueprintable)
class TERGAME_API UTerTargetCornerScanWidget : public UTerUIUserWidget
{
    GENERATED_BODY()

public:
    UTerTargetCornerScanWidget(const FObjectInitializer& ObjectInitializer);

    // --- 코너스캔 내부 배경에 사용할 UI 머티리얼/인스턴스. None이면 배경을 그리지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Background")
    TObjectPtr<UMaterialInterface> BackgroundMaterial;

    // --- 배경색/불투명도 배율. 머티리얼 자체 색상·알파에 곱한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Background")
    FLinearColor BackgroundTint = FLinearColor::White;

    // --- 소멸 진행에 따라 배경도 함께 사라진다. BP 위젯 계층이나 슬롯은 변경하지 않는다.
    void SetMarkerState(const FGeometry& SourceGeometry, const FBox2D& Bounds,
        const FTerTargetCornerScanSettings& Settings, float Elapsed, float EraseStart,
        float Expansion, float Thickness, FLinearColor Color, bool bVisible,
        const FMargin& InBackgroundPadding, const FMargin& InCornerPadding = FMargin(0.0f),
        const FMargin& InCornerInsetRatio = FMargin(0.0f));

protected:
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
        const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
        const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
    friend class FTerTargetPresentationTest;
    void PaintCornerScan(const FGeometry& Geometry, FSlateWindowElementList& DrawElements,
        int32 LayerId, const FLinearColor& Tint) const;
    void PaintInnerDots(const FGeometry& Geometry, FSlateWindowElementList& DrawElements,
        int32 LayerId, const FLinearColor& Tint) const;
    static FVector2D GetMarkerPerimeterPoint(double Distance, const FBox2D& Bounds);
    FBox2D GetCornerBounds(float Scale) const;
    FBox2D GetBackgroundBounds(float Scale) const;
    static float EvaluateScanProgress(const UCurveFloat* Curve, float Time, bool bEaseOut = false);

    UPROPERTY(Transient)
    FTerTargetCornerScanSettings CornerScan;

    FBox2D ScreenBounds = FBox2D(ForceInit); // 마커 위젯 로컬 좌표의 렌더박스
    float ScanElapsed = 0.0f;
    float ScanEraseStart = 0.0f;
    float MarkerExpansion = 1.0f;
    float LineThickness = 2.0f;
    FLinearColor MarkerColor = FLinearColor::White;
    FMargin BackgroundPadding;
    FMargin CornerPadding;
    FMargin CornerInsetRatio;
    bool bMarkerVisible = false;
    // --- 그리기마다 임시 배열을 만들지 않고 코너/점 좌표 버퍼를 재사용한다.
    mutable TArray<FVector2D> DrawPoints;
};
