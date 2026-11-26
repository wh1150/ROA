#include "UI/TargetInfo/TerTargetCornerScanWidget.h"

#include "Curves/CurveFloat.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "Rendering/DrawElementTypes.h"
#include "Styling/CoreStyle.h"

UTerTargetCornerScanWidget::UTerTargetCornerScanWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    bUseWorldTime = true;
    DrawPoints.Reserve(6);
}

void UTerTargetCornerScanWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    OnBackgroundMaterialChanged(BackgroundMaterial);
}

void UTerTargetCornerScanWidget::NativeConstruct()
{
    Super::NativeConstruct();
    ResetTracking();
    bBackgroundFrameValid = false;
    OnBackgroundMaterialChanged(BackgroundMaterial);
    UpdateBackgroundFrame();
}

void UTerTargetCornerScanWidget::ResetTracking()
{
    bTrackingInitialized = false;
    TrackingViewSize = FVector2D::ZeroVector;
    ScreenBounds.Init();
}

FVector2D UTerTargetCornerScanWidget::TrackVector(FVector2D Current, FVector2D Target,
    float ScreenUnit, float DeltaTime, float Speed, float DistanceGain, float MaxSpeed, float DeadZone)
{
    const FVector2D Difference = Target - Current;
    const double Distance = Difference.Size();
    const double DeadZoneDistance = FMath::Max(0.0f, DeadZone) * ScreenUnit;
    if (DeltaTime <= 0.0f || Distance <= FMath::Max(DeadZoneDistance, double(UE_SMALL_NUMBER)))
    {
        return Current;
    }
    const float BaseSpeed = FMath::Max(0.0f, Speed);
    const double TrackingSpeed = FMath::Min(double(FMath::Max(BaseSpeed, MaxSpeed)),
        BaseSpeed + FMath::Max(0.0f, DistanceGain) * Distance / ScreenUnit);
    const double Follow = 1.0 - FMath::Exp(-TrackingSpeed * DeltaTime);
    // 데드존 경계까지만 추적하여 작은 오차를 매 프레임 쫓는 떨림과 오버슈트를 방지한다.
    return Current + Difference * (Follow * (1.0 - DeadZoneDistance / Distance));
}

void UTerTargetCornerScanWidget::UpdateTrackedBounds(const FBox2D& Bounds,
    FVector2D ViewSize, float DeltaTime)
{
    if (!Bounds.bIsValid || Bounds.GetSize().GetMin() <= 0.0)
    {
        ResetTracking();
        return;
    }
    if (CornerLengthPixels >= 0.0f || !bDampedTracking || !bTrackingInitialized || !bMarkerVisible)
    {
        ScreenBounds = Bounds;
        TrackingViewSize = ViewSize;
        bTrackingInitialized = bMarkerVisible;
        return;
    }
    // 해상도·DPI 변경은 이전 표시 비율을 유지한다. 카메라/대상 이동만 추적 오차로 처리한다.
    if (ViewSize.GetMin() > UE_SMALL_NUMBER && TrackingViewSize.GetMin() > UE_SMALL_NUMBER
        && !TrackingViewSize.Equals(ViewSize))
    {
        const FVector2D Resize = ViewSize / TrackingViewSize;
        ScreenBounds = FBox2D(ScreenBounds.Min * Resize, ScreenBounds.Max * Resize);
    }
    TrackingViewSize = ViewSize;
    if (DeltaTime <= 0.0f) return;
    const float ScreenUnit = FMath::Max(1.0, ViewSize.GetMin());
    const FVector2D Center = TrackVector(ScreenBounds.GetCenter(), Bounds.GetCenter(), ScreenUnit,
        DeltaTime, PositionTrackingSpeed, PositionDistanceGain, MaxPositionTrackingSpeed, PositionDeadZone);
    const FVector2D Size = TrackVector(ScreenBounds.GetSize(), Bounds.GetSize(), ScreenUnit,
        DeltaTime, SizeTrackingSpeed, SizeDistanceGain, MaxSizeTrackingSpeed, SizeDeadZone);
    ScreenBounds = FBox2D(Center - Size * 0.5, Center + Size * 0.5);
}

void UTerTargetCornerScanWidget::SetBackgroundMaterial(UMaterialInterface* Material)
{
    if (BackgroundMaterial == Material) return;
    BackgroundMaterial = Material;
    OnBackgroundMaterialChanged(Material);
    UpdateBackgroundFrame();
}

void UTerTargetCornerScanWidget::UpdateBackgroundFrame()
{
    const FBox2D Bounds = GetBackgroundBounds(GetCachedGeometry().Scale);
    const bool bVisible = bMarkerVisible && BackgroundMaterial && Bounds.bIsValid;
    const FVector2D Position = bVisible ? Bounds.Min : LastBackgroundPosition;
    const FVector2D Size = bVisible ? Bounds.GetSize() : LastBackgroundSize;
    FLinearColor Color = BackgroundTint;
    Color.A *= bVisible ? CornerReveal * FMath::Clamp(MarkerExpansion, 0.0f, 1.0f) : 0.0f;
    if (bBackgroundFrameValid && Position.Equals(LastBackgroundPosition)
        && Size.Equals(LastBackgroundSize) && Color.Equals(LastBackgroundColor)) return;
    bBackgroundFrameValid = true;
    LastBackgroundPosition = Position;
    LastBackgroundSize = Size;
    LastBackgroundColor = Color;
    OnBackgroundFrameChanged(Position, Size, Color);
}

void UTerTargetCornerScanWidget::SetMarkerState(const FGeometry& SourceGeometry,
    const FBox2D& Bounds, const FTerTargetCornerScanSettings& Settings, float Elapsed,
    float EraseStart, float Expansion, float Thickness,
    FLinearColor Color, bool bVisible, const FMargin& InBackgroundPadding,
    const FMargin& InCornerPadding, const FMargin& InCornerInsetRatio, float DeltaTime,
    float InCornerReveal, float InDotReveal)
{
    FBox2D TargetBounds(ForceInit);
    const FGeometry& MarkerGeometry = GetCachedGeometry();
    if (Bounds.bIsValid)
    {
        // RetainerBox 안에서는 Tick/Paint의 절대좌표계가 달라, 같은 Tick 공간에서 마커 로컬로 변환한다.
        TargetBounds += MarkerGeometry.AbsoluteToLocal(SourceGeometry.LocalToAbsolute(Bounds.Min));
        TargetBounds += MarkerGeometry.AbsoluteToLocal(SourceGeometry.LocalToAbsolute(Bounds.Max));
    }
    CornerScan = Settings;
    ScanElapsed = Elapsed;
    ScanEraseStart = EraseStart;
    MarkerExpansion = Expansion;
    CornerReveal = InCornerReveal;
    DotReveal = InDotReveal;
    LineThickness = Thickness;
    MarkerColor = Color;
    bMarkerVisible = bVisible;
    const FVector2D ViewSize = MarkerGeometry.GetLocalSize().GetMin() > UE_SMALL_NUMBER
        ? MarkerGeometry.GetLocalSize() : SourceGeometry.GetLocalSize();
    UpdateTrackedBounds(TargetBounds, ViewSize, DeltaTime);
    BackgroundPadding = InBackgroundPadding;
    CornerPadding = InCornerPadding;
    CornerInsetRatio = InCornerInsetRatio;
    UpdateBackgroundFrame();
    if (const TSharedPtr<SWidget> Cached = GetCachedWidget())
    {
        Cached->Invalidate(EInvalidateWidgetReason::Paint);
    }
}

void UTerTargetCornerScanWidget::SetScanSequenceFrame(float InCornerLengthPixels, float InDotOpacity)
{
    CornerLengthPixels = InCornerLengthPixels;
    DotOpacity = InDotOpacity;
}

int32 UTerTargetCornerScanWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
    const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
    const FWidgetStyle& Style, bool bParentEnabled) const
{
    int32 LastLayer = Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId,
        Style, bParentEnabled);
    if (!bMarkerVisible || !ScreenBounds.bIsValid) return LastLayer;
    if (ScreenBounds.GetSize().GetMin() <= 0.0) return LastLayer;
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
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const FBox2D FinalBounds = GetCornerBounds(Scale);
    if (!FinalBounds.bIsValid) return;
    if (CornerLengthPixels >= 0.0f)
    {
        const FVector2D Arms = FVector2D(CornerLengthPixels * CornerReveal / Scale);
        FLinearColor Color = MarkerColor * Tint;
        Color.A *= FMath::Min(LineThickness, 1.0f);
        for (int32 Index = 0; CornerReveal > 0.0f && Index < 4; ++Index)
        {
            const bool bRight = (Index & 1) != 0;
            const bool bBottom = (Index & 2) != 0;
            const FVector2D Corner(bRight ? FinalBounds.Max.X : FinalBounds.Min.X,
                bBottom ? FinalBounds.Max.Y : FinalBounds.Min.Y);
            DrawPoints.Reset(3);
            DrawPoints.Add(Corner + FVector2D(bRight ? -Arms.X : Arms.X, 0.0));
            DrawPoints.Add(Corner);
            DrawPoints.Add(Corner + FVector2D(0.0, bBottom ? -Arms.Y : Arms.Y));
            UTerUIEffectLibrary::MakeStroke(OutDrawElements, LayerId, Geometry, DrawPoints,
                Color, FMath::Max(LineThickness, 1.0f) / Scale);
        }
        PaintInnerDots(Geometry, OutDrawElements, LayerId, Tint);
        return;
    }
    float CurrentScale;
    float CurrentRotation;
    CornerScan.EvaluateCornerTransform(ScanElapsed, CurrentScale, CurrentRotation);
    const FVector2D Center = FinalBounds.GetCenter();
    // 소멸 구간에는 리드라인 수렴과 같은 진행률로 박스 자체도 중앙으로 축소한다.
    const FVector2D Extent = FinalBounds.GetSize() * 0.5
        * CurrentScale * FMath::Clamp(MarkerExpansion, 0.0f, 1.0f);
    const FBox2D CornerBounds(Center - Extent, Center + Extent);
    const float Angle = FMath::DegreesToRadians(CurrentRotation);
    const double Sin = FMath::Sin(Angle);
    const double Cos = FMath::Cos(Angle);
    FLinearColor Color = MarkerColor * Tint;
    Color.A *= ScanElapsed < CornerScan.CornerBlinkDuration
        ? UTerUIEffectLibrary::GetToggleBlink(ScanElapsed / CornerScan.CornerBlinkDuration, 3) : 1.0f;
    Color.A *= FMath::Min(LineThickness, 1.0f);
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
    for (int32 Index = 0; Index < 4; ++Index)
    {
        UTerUIEffectLibrary::BuildCornerStroke(CornerBounds.Min, CornerBounds.Max, Index,
            CornerScan.CornerLength / Scale, CornerReveal, Erase[Index], DrawPoints);
        for (FVector2D& Point : DrawPoints)
        {
            const FVector2D Offset = Point - Center;
            Point = Center + FVector2D(Offset.X * Cos - Offset.Y * Sin,
                Offset.X * Sin + Offset.Y * Cos);
        }
        UTerUIEffectLibrary::MakeStroke(OutDrawElements, LayerId, Geometry, DrawPoints,
            Color, FMath::Max(LineThickness, 1.0f) / Scale);
    }
    PaintInnerDots(Geometry, OutDrawElements, LayerId, Tint);
}

void UTerTargetCornerScanWidget::PaintInnerDots(const FGeometry& Geometry,
    FSlateWindowElementList& DrawElements, int32 LayerId, const FLinearColor& Tint) const
{
    const float Age = ScanElapsed - CornerScan.GetCornerArrivalTime();
    if (CornerLengthPixels >= 0.0f ? DotOpacity <= 0.0f
        : DotReveal == 0.0f || (DotReveal < 0.0f && Age < 0.0f)) return;
    FTerUIInnerDotSettings Settings;
    Settings.ExpandDuration = FMath::Max(0.0f, CornerScan.InnerExpandDuration);
    Settings.BlinkDuration = FMath::Max(0.0f, CornerScan.InnerBlinkDuration);
    Settings.FadeDuration = CornerScan.InnerFadeDuration;
    Settings.ExpansionCurve = CornerScan.InnerExpansionCurve;
    Settings.FadeCurve = CornerScan.InnerFadeCurve;
    const float MoveAge = Age - FMath::Max(0.0f, CornerScan.DotDuration);
    FTerUIInnerDotFrame Frame = UTerUIEffectLibrary::EvaluateInnerDots(MoveAge, Settings);
    const float BlinkAge = MoveAge - Settings.ExpandDuration;
    if (BlinkAge >= 0.0f && BlinkAge < Settings.BlinkDuration)
    {
        Frame.Opacity = UTerUIEffectLibrary::GetToggleBlink(BlinkAge / Settings.BlinkDuration, 3);
    }
    if (Age < CornerScan.DotDuration && CornerScan.DotOpacityCurve)
    {
        Frame.Opacity *= EvaluateScanProgress(CornerScan.DotOpacityCurve, Age / CornerScan.DotDuration);
    }
    if (CornerLengthPixels >= 0.0f)
    {
        Frame.Expansion = DotReveal;
        Frame.Opacity = DotOpacity;
    }
    else if (DotReveal >= 0.0f)
    {
        Frame.Expansion = DotReveal;
        Frame.Opacity = DotReveal * FMath::Clamp(MarkerExpansion, 0.0f, 1.0f);
    }
    if (Frame.Opacity <= 0.0f) return;
    const FBox2D DotBounds = CornerLengthPixels >= 0.0f ? GetCornerBounds(Geometry.Scale) : ScreenBounds;
    const FVector2D Extent = DotBounds.GetSize() * 0.5 * FMath::Lerp(
        FMath::Max(0.0f, CornerScan.InnerStartRatio), FMath::Max(0.0f, CornerScan.InnerEndRatio),
        Frame.Expansion);
    UTerUIEffectLibrary::BuildDiamondDots(Extent, DrawPoints);
    const double DotSize = FMath::Max(0.0f, CornerScan.DotSize)
        / FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    FLinearColor Color = MarkerColor * Tint;
    Color.A *= Frame.Opacity;
    for (const FVector2D& Offset : DrawPoints)
    {
        FSlateDrawElement::MakeBox(DrawElements, LayerId,
            Geometry.ToPaintGeometry(FVector2D(DotSize), FSlateLayoutTransform(
                DotBounds.GetCenter() + Offset - FVector2D(DotSize * 0.5))),
            FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")), ESlateDrawEffect::None, Color);
    }
}
