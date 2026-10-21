#include "UI/TargetInfo/TerTargetCornerScanWidget.h"

#include "Curves/CurveFloat.h"
#include "Rendering/DrawElementTypes.h"
#include "Styling/CoreStyle.h"

UTerTargetCornerScanWidget::UTerTargetCornerScanWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    bUseWorldTime = true;
}

void UTerTargetCornerScanWidget::SetMarkerState(const FGeometry& SourceGeometry,
    const FBox2D& Bounds, const FTerTargetCornerScanSettings& Settings, float Elapsed,
    float EraseStart, float InnerDuration, float Expansion, float Thickness,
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
    InnerExpandDuration = InnerDuration;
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
    Time = FMath::Clamp(Time, 0.0f, 1.0f);
    if (Time <= 0.0f || Time >= 1.0f) return Time;
    if (Curve) return FMath::Clamp(Curve->GetFloatValue(Time), 0.0f, 1.0f);
    return bEaseOut ? FMath::InterpEaseOut(0.0f, 1.0f, Time, 3.0f) : Time;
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
    const FVector2D Size = Bounds.GetSize();
    const double Perimeter = 2.0 * (Size.X + Size.Y);
    if (Perimeter <= UE_SMALL_NUMBER) return Bounds.Min;
    Distance = FMath::Fmod(Distance, Perimeter);
    if (Distance < 0.0) Distance += Perimeter;
    if (Distance <= Size.X) return Bounds.Min + FVector2D(Distance, 0.0);
    Distance -= Size.X;
    if (Distance <= Size.Y) return FVector2D(Bounds.Max.X, Bounds.Min.Y + Distance);
    Distance -= Size.Y;
    if (Distance <= Size.X) return Bounds.Max - FVector2D(Distance, 0.0);
    return FVector2D(Bounds.Min.X, Bounds.Max.Y - (Distance - Size.X));
}

void UTerTargetCornerScanWidget::PaintCornerScan(const FGeometry& Geometry,
    FSlateWindowElementList& OutDrawElements, int32 LayerId, const FLinearColor& Tint) const
{
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const FBox2D CornerBounds = GetCornerBounds(Scale);
    const FVector2D Size = CornerBounds.bIsValid ? CornerBounds.GetSize() : FVector2D::ZeroVector;
    const double Length = FMath::Min(FMath::Max(0.0f, CornerScan.CornerLength) / Scale,
        FMath::Min(Size.X, Size.Y) * 0.5);
    const double DotSize = FMath::Max(0.0f, CornerScan.DotSize) / Scale;
    FLinearColor Color = MarkerColor;
    Color *= Tint;
    const float GrowthTime = ScanElapsed - FMath::Max(0.0f, CornerScan.DotDuration);
    const float GrowDuration = FMath::Max(0.01f, CornerScan.GrowDuration);
    const float Growth = EvaluateScanProgress(CornerScan.GrowthCurve,
        GrowthTime / GrowDuration, true);
    const float DotTime = FMath::Clamp(ScanElapsed
        / FMath::Max(UE_SMALL_NUMBER, CornerScan.DotDuration), 0.0f, 1.0f);
    const float DotOpacity = CornerScan.DotOpacityCurve
        ? FMath::Clamp(CornerScan.DotOpacityCurve->GetFloatValue(DotTime), 0.0f, 1.0f) : 1.0f;
    const float EraseStart = ScanEraseStart;
    const double Perimeter = 2.0 * (Size.X + Size.Y);
    const double Corners[] = { 0.0, Size.X, Size.X + Size.Y, 2.0 * Size.X + Size.Y };
    const float Staggers[] = { 0.0f, 0.65f, 0.25f, 1.0f };
    const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
    for (int32 Index = 0; CornerBounds.bIsValid && Index < 4; ++Index)
    {
        if (GrowthTime < 0.0f)
        {
            FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
                Geometry.ToPaintGeometry(FVector2D(DotSize), FSlateLayoutTransform(
                    GetMarkerPerimeterPoint(Corners[Index], CornerBounds) - FVector2D(DotSize * 0.5))),
                Brush, ESlateDrawEffect::None, Color * FLinearColor(1, 1, 1, DotOpacity));
            continue;
        }
        // 모서리별 시간차를 두고 둘레를 시계방향으로 따라가며 선 길이를 줄인다.
        const float Erase = EvaluateScanProgress(CornerScan.EraseCurve,
            (ScanElapsed - EraseStart
            - FMath::Max(0.0f, CornerScan.EraseStagger) * Staggers[Index])
            / FMath::Max(0.01f, CornerScan.EraseDuration));
        if (Erase >= 1.0f) continue;
        const double Start = Corners[Index] - Length * Growth + Erase * Length * 3.0;
        const double End = Start + 2.0 * Length * Growth * (1.0 - Erase);
        TArray<FVector2D> Points;
        Points.Add(GetMarkerPerimeterPoint(Start, CornerBounds));
        for (int32 Cycle = -1; Cycle <= 1; ++Cycle)
        {
            for (double Corner : Corners)
            {
                const double Boundary = Corner + Cycle * Perimeter;
                if (Boundary > Start && Boundary < End)
                    Points.Add(GetMarkerPerimeterPoint(Boundary, CornerBounds));
            }
        }
        Points.Add(GetMarkerPerimeterPoint(End, CornerBounds));
        const float Thickness = LineThickness;
        FLinearColor StrokeColor = Color;
        // Slate AA의 최소 필터 폭은 유지하고 1px 미만 두께는 픽셀 커버리지로 반영한다.
        StrokeColor.A *= FMath::Min(Thickness, 1.0f);
        FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geometry.ToPaintGeometry(),
            Points, ESlateDrawEffect::None, StrokeColor, true, FMath::Max(Thickness, 1.0f) / Scale);
    }
    const float ExpandDuration = InnerExpandDuration;
    float Expand = ExpandDuration > 0.0f
        ? EvaluateScanProgress(CornerScan.InnerExpansionCurve,
            GrowthTime / ExpandDuration, true) : 1.0f;
    if (GrowthTime < 0.0f) Expand = 0.0f;
    const float BlinkTime = GrowthTime - ExpandDuration;
    const float BlinkDuration = FMath::Max(0.0f, CornerScan.InnerBlinkDuration);
    const float FadeDuration = FMath::Max(0.0f, CornerScan.InnerFadeDuration);
    float Alpha = 1.0f;
    if (BlinkTime >= BlinkDuration)
        Alpha = FadeDuration > 0.0f
            ? 1.0f - EvaluateScanProgress(CornerScan.InnerFadeCurve,
                (BlinkTime - BlinkDuration) / FadeDuration) : 0.0f;
    else if (BlinkTime >= 0.0f)
    {
        Alpha = CornerScan.InnerBlinkCurve
            ? FMath::Clamp(CornerScan.InnerBlinkCurve->GetFloatValue(
                BlinkTime / FMath::Max(UE_SMALL_NUMBER, BlinkDuration)), 0.0f, 1.0f)
            : FMath::Fmod(BlinkTime, FMath::Max(0.01f, CornerScan.BlinkInterval))
                < FMath::Max(0.01f, CornerScan.BlinkInterval) * 0.5f ? 1.0f : 0.0f;
    }
    if (GrowthTime < 0.0f) Alpha *= DotOpacity;
    if (Alpha <= 0.0f) return;
    Color.A *= Alpha;
    // 반경의 상한을 두지 않아 내부 점이 외부 사각형 밖까지 확장될 수 있다.
    const FVector2D Extent = ScreenBounds.GetSize() * 0.5
        * FMath::Lerp(FMath::Max(0.0f, CornerScan.InnerStartRatio),
            FMath::Max(0.0f, CornerScan.InnerEndRatio), Expand);
    const FVector2D Center = ScreenBounds.GetCenter();
    const FVector2D Dots[] = { FVector2D(0.0, -Extent.Y), FVector2D(Extent.X, 0.0),
        FVector2D(0.0, Extent.Y), FVector2D(-Extent.X, 0.0) };
    for (const FVector2D& Offset : Dots)
    {
        FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
            Geometry.ToPaintGeometry(FVector2D(DotSize),
                FSlateLayoutTransform(Center + Offset - FVector2D(DotSize * 0.5))),
            Brush, ESlateDrawEffect::None, Color);
    }
}

