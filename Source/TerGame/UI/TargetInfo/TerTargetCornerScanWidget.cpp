#include "UI/TargetInfo/TerTargetCornerScanWidget.h"

#include "Curves/CurveFloat.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "Rendering/DrawElementTypes.h"

UTerTargetCornerScanWidget::UTerTargetCornerScanWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    bUseWorldTime = true;
    DrawPoints.Reserve(6);
}

void UTerTargetCornerScanWidget::SetMarkerState(const FGeometry& SourceGeometry,
    const FBox2D& Bounds, const FTerTargetCornerScanSettings& Settings, float Elapsed,
    float EraseStart, float Expansion, float Thickness,
    FLinearColor Color, bool bVisible, const FMargin& InBackgroundPadding,
    const FMargin& InCornerPadding, const FMargin& InCornerInsetRatio)
{
    AbsoluteBounds.Init();
    if (Bounds.bIsValid)
    {
        AbsoluteBounds += SourceGeometry.LocalToAbsolute(Bounds.Min);
        AbsoluteBounds += SourceGeometry.LocalToAbsolute(Bounds.Max);
    }
    CornerScan = Settings;
    ScanElapsed = Elapsed;
    ScanEraseStart = EraseStart;
    MarkerExpansion = Expansion;
    LineThickness = Thickness;
    MarkerColor = Color;
    bMarkerVisible = bVisible;
    BackgroundPadding = InBackgroundPadding;
    CornerPadding = InCornerPadding;
    CornerInsetRatio = InCornerInsetRatio;
    if (const TSharedPtr<SWidget> Cached = GetCachedWidget())
    {
        Cached->Invalidate(EInvalidateWidgetReason::Paint);
    }
}

int32 UTerTargetCornerScanWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
    const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
    const FWidgetStyle& Style, bool bParentEnabled) const
{
    int32 LastLayer = Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId,
        Style, bParentEnabled);
    if (!bMarkerVisible || !AbsoluteBounds.bIsValid) return LastLayer;
    ScreenBounds = FBox2D(Geometry.AbsoluteToLocal(AbsoluteBounds.Min),
        Geometry.AbsoluteToLocal(AbsoluteBounds.Max));
    if (ScreenBounds.GetSize().GetMin() <= 0.0) return LastLayer;
    // 계산된 렌더박스 안에만 배경을 그리며 BP의 위젯 크기·슬롯은 덮어쓰지 않는다.
    if (BackgroundMaterial)
    {
        const float Expansion = FMath::Clamp(MarkerExpansion, 0.0f, 1.0f);
        const FBox2D Bounds = GetBackgroundBounds(Geometry.Scale);
        if (Bounds.bIsValid)
        {
            FSlateBrush Background;
            Background.SetResourceObject(BackgroundMaterial);
            Background.DrawAs = ESlateBrushDrawType::Image;
            FLinearColor Tint = BackgroundTint * Style.GetColorAndOpacityTint();
            Tint.A *= Expansion;
            FSlateDrawElement::MakeBox(DrawElements, ++LastLayer,
                Geometry.ToPaintGeometry(Bounds.GetSize(), FSlateLayoutTransform(Bounds.Min)), &Background,
                ESlateDrawEffect::None, Tint);
        }
    }
    PaintCornerScan(Geometry, DrawElements, ++LastLayer, Style.GetColorAndOpacityTint());
    return LastLayer;
}

FBox2D UTerTargetCornerScanWidget::GetBackgroundBounds(float Scale) const
{
    if (!ScreenBounds.bIsValid) return FBox2D(ForceInit);
    Scale = FMath::Max(Scale, UE_SMALL_NUMBER);
    const FVector2D Min = ScreenBounds.Min + FVector2D(
        FMath::Max(0.0f, BackgroundPadding.Left), FMath::Max(0.0f, BackgroundPadding.Top)) / Scale;
    const FVector2D Max = ScreenBounds.Max - FVector2D(
        FMath::Max(0.0f, BackgroundPadding.Right), FMath::Max(0.0f, BackgroundPadding.Bottom)) / Scale;
    const float Expansion = FMath::Clamp(MarkerExpansion, 0.0f, 1.0f);
    if (Min.X >= Max.X || Min.Y >= Max.Y || Expansion <= 0.0f) return FBox2D(ForceInit);
    // 소멸할 때 패딩도 함께 수렴시켜 비대칭 여백이어도 렌더박스 중앙에서 끝난다.
    const FVector2D Center = ScreenBounds.GetCenter();
    return FBox2D(Center + (Min - Center) * Expansion, Center + (Max - Center) * Expansion);
}

float UTerTargetCornerScanWidget::EvaluateScanProgress(const UCurveFloat* Curve, float Time,
    bool bEaseOut)
{
    return UTerUIEffectLibrary::EvaluateProgress(Curve, Time, bEaseOut);
}

FBox2D UTerTargetCornerScanWidget::GetCornerBounds(float Scale) const
{
    if (!ScreenBounds.bIsValid) return FBox2D(ForceInit);
    const float Factor = FMath::Clamp(MarkerExpansion, 0.0f, 1.0f)
        / FMath::Max(Scale, UE_SMALL_NUMBER);
    // 비대칭 여백도 축소가 끝나면 원래 렌더박스 중앙으로 수렴한다.
    const FVector2D Size = ScreenBounds.GetSize();
    // 비율 여백은 현재 렌더박스 크기를 사용해 화면 배율과 무관하며 상자가 줄면 함께 줄어든다.
    const FVector2D Min = ScreenBounds.Min
        + FVector2D(Size.X * CornerInsetRatio.Left, Size.Y * CornerInsetRatio.Top)
        - FVector2D(CornerPadding.Left, CornerPadding.Top) * Factor;
    const FVector2D Max = ScreenBounds.Max
        - FVector2D(Size.X * CornerInsetRatio.Right, Size.Y * CornerInsetRatio.Bottom)
        + FVector2D(CornerPadding.Right, CornerPadding.Bottom) * Factor;
    return Min.X < Max.X && Min.Y < Max.Y ? FBox2D(Min, Max) : FBox2D(ForceInit);
}

FVector2D UTerTargetCornerScanWidget::GetMarkerPerimeterPoint(double Distance, const FBox2D& Bounds)
{
    return UTerUIEffectLibrary::GetMarkerPerimeterPoint(Distance, Bounds);
}

void UTerTargetCornerScanWidget::PaintCornerScan(const FGeometry& Geometry,
    FSlateWindowElementList& OutDrawElements, int32 LayerId, const FLinearColor& Tint) const
{
    const FBox2D CornerBounds = GetCornerBounds(FMath::Max(Geometry.Scale, UE_SMALL_NUMBER));
    // 모서리별 시간차를 두고 둘레를 시계방향으로 따라가며 선 길이를 줄인다. 생성 연출은 공통 함수가 담당한다.
    const float Staggers[] = { 0.0f, 0.65f, 0.25f, 1.0f };
    float Erase[4];
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Erase[Index] = EvaluateScanProgress(CornerScan.EraseCurve,
            (ScanElapsed - ScanEraseStart
            - FMath::Max(0.0f, CornerScan.EraseStagger) * Staggers[Index])
            / FMath::Max(0.01f, CornerScan.EraseDuration));
    }
    UTerUIEffectLibrary::MakeCornerScan(OutDrawElements, LayerId, Geometry, CornerBounds, ScreenBounds,
        CornerScan.ToAppearSettings(), ScanElapsed, MarkerColor * Tint, LineThickness, DrawPoints, Erase);
}
