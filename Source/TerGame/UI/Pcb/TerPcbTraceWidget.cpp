#include "UI/Pcb/TerPcbTraceWidget.h"

#include "Rendering/DrawElements.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPcbTraceWidget)

namespace TerPcbTracePrivate
{
    double PathLength(const TArray<FVector2D>& Points)
    {
        double Length = 0.0;
        for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
        {
            Length += FVector2D::Distance(Points[Index], Points[Index + 1]);
        }
        return Length;
    }

    // --- 경로에서 시작 기준 거리 From~To 구간만 OutPoints에 담는다.
    void TrimRange(const TArray<FVector2D>& Points, const double From, const double To, TArray<FVector2D>& OutPoints)
    {
        OutPoints.Reset();
        if (Points.Num() < 2 || To <= From)
        {
            return;
        }
        double Walked = 0.0;
        for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
        {
            const FVector2D& A = Points[Index];
            const FVector2D& B = Points[Index + 1];
            const double Segment = FVector2D::Distance(A, B);
            if (Segment <= UE_KINDA_SMALL_NUMBER)
            {
                continue;
            }
            const double SegStart = Walked;
            const double SegEnd = Walked + Segment;
            Walked = SegEnd;
            if (SegEnd < From || SegStart > To)
            {
                continue;
            }
            const double T0 = FMath::Clamp((From - SegStart) / Segment, 0.0, 1.0);
            const double T1 = FMath::Clamp((To - SegStart) / Segment, 0.0, 1.0);
            if (OutPoints.IsEmpty())
            {
                OutPoints.Add(FMath::Lerp(A, B, T0));
            }
            OutPoints.Add(FMath::Lerp(A, B, T1));
            if (SegEnd >= To)
            {
                break;
            }
        }
    }

    // --- 경로를 옆으로 Offset만큼 평행 이동한다. 꼭짓점은 앞뒤 법선의 중간 방향(마이터)으로 밀어 간격을 유지한다.
    void OffsetPolyline(const TArray<FVector2D>& Points, const double Offset, TArray<FVector2D>& OutPoints)
    {
        OutPoints.Reset();
        const int32 Num = Points.Num();
        if (Num < 2 || FMath::IsNearlyZero(Offset))
        {
            OutPoints = Points;
            return;
        }
        for (int32 Index = 0; Index < Num; ++Index)
        {
            const int32 Prev = FMath::Max(Index, 1);
            const int32 Next = FMath::Min(Index + 1, Num - 1);
            const FVector2D DirPrev = (Points[Prev] - Points[Prev - 1]).GetSafeNormal();
            const FVector2D DirNext = (Points[Next] - Points[Next - 1]).GetSafeNormal();
            const FVector2D NormalPrev(-DirPrev.Y, DirPrev.X);
            const FVector2D NormalNext(-DirNext.Y, DirNext.X);
            const FVector2D Miter = (NormalPrev + NormalNext).GetSafeNormal();
            const double Scale = 1.0 / FMath::Max(FVector2D::DotProduct(Miter, NormalNext), 0.3);
            OutPoints.Add(Points[Index] + Miter * (Offset * Scale));
        }
    }
}

void UTerPcbTraceWidget::SetReveal(const float InReveal)
{
    Reveal = FMath::Clamp(InReveal, 0.0f, 1.0f);
    Invalidate(EInvalidateWidgetReason::Paint);
}

void UTerPcbTraceWidget::SetPoints(const FVector2D InStart, const FVector2D InEnd)
{
    StartPoint = InStart;
    EndPoint = InEnd;
    Invalidate(EInvalidateWidgetReason::Paint);
}

void UTerPcbTraceWidget::SetLineStyle(const FLinearColor InColor, const float InThickness)
{
    Color = InColor;
    Thickness = FMath::Max(InThickness, 0.5f);
    Invalidate(EInvalidateWidgetReason::Paint);
}

void UTerPcbTraceWidget::BuildPath(const FVector2D& Start, const FVector2D& End, TArray<FVector2D>& OutPoints) const
{
    OutPoints.Reset();
    OutPoints.Add(Start);
    const FVector2D Delta = End - Start;
    const bool bHorizontal = PrimaryAxis == ETerPcbPrimaryAxis::Horizontal
        || (PrimaryAxis == ETerPcbPrimaryAxis::Auto && FMath::Abs(Delta.X) >= FMath::Abs(Delta.Y));
    const double Primary = bHorizontal ? Delta.X : Delta.Y;
    const double Secondary = bHorizontal ? Delta.Y : Delta.X;
    const double PrimaryAbs = FMath::Abs(Primary);
    const double SecondaryAbs = FMath::Abs(Secondary);
    const int32 Segments = FMath::Clamp(BendCount, 0, 8) + 1;
    if (Segments == 1 || SecondaryAbs < UE_KINDA_SMALL_NUMBER)
    {
        OutPoints.Add(End);
        return;
    }
    // --- 구간은 곧은 것과 사선이 번갈아 온다. 사선 구간들이 옆 방향 차이(Secondary)를 똑같이 나눠 맡는다.
    const int32 DiagonalCount = bStartWithDiagonal ? (Segments + 1) / 2 : Segments / 2;
    const int32 StraightCount = Segments - DiagonalCount;
    const double DiagonalSide = SecondaryAbs / DiagonalCount;
    const double Angle = FMath::DegreesToRadians(FMath::Clamp(BendAngle, 5.0f, 90.0f));
    double DiagonalForward = BendAngle >= 89.9f ? 0.0 : DiagonalSide / FMath::Tan(Angle);
    // --- 두 점 사이가 좁아 그 각도로 다 못 가면 사선만으로 채운다(더 가파르게 꺾인다).
    if (DiagonalForward * DiagonalCount > PrimaryAbs)
    {
        DiagonalForward = PrimaryAbs / DiagonalCount;
    }
    const double StraightTotal = FMath::Max(PrimaryAbs - DiagonalForward * DiagonalCount, 0.0);
    // --- 곧은 구간 길이 배분: Bend Bias가 작을수록 앞쪽이 짧다(꺾임이 시작 점 가까이).
    TArray<double, TInlineAllocator<9>> StraightLengths;
    double WeightSum = 0.0;
    for (int32 Index = 0; Index < StraightCount; ++Index)
    {
        double Weight = 1.0;
        if (StraightCount > 1)
        {
            const double Alpha = static_cast<double>(Index) / (StraightCount - 1);
            Weight = FMath::Lerp(2.0 * BendBias, 2.0 * (1.0 - BendBias), Alpha) + 0.001;
        }
        StraightLengths.Add(Weight);
        WeightSum += Weight;
    }
    for (double& Length : StraightLengths)
    {
        Length = StraightTotal * Length / FMath::Max(WeightSum, UE_SMALL_NUMBER);
    }
    const double PrimarySign = Primary >= 0.0 ? 1.0 : -1.0;
    const double SecondarySign = Secondary >= 0.0 ? 1.0 : -1.0;
    FVector2D Walker = Start;
    int32 StraightIndex = 0;
    for (int32 Segment = 0; Segment < Segments; ++Segment)
    {
        const bool bDiagonal = bStartWithDiagonal ? (Segment % 2 == 0) : (Segment % 2 == 1);
        const double Forward = bDiagonal ? DiagonalForward : StraightLengths[StraightIndex++];
        const double Side = bDiagonal ? DiagonalSide : 0.0;
        const FVector2D Step = bHorizontal
            ? FVector2D(Forward * PrimarySign, Side * SecondarySign)
            : FVector2D(Side * SecondarySign, Forward * PrimarySign);
        Walker += Step;
        if (!Step.IsNearlyZero(0.01))
        {
            OutPoints.Add(Walker);
        }
    }
    // --- 계산 오차를 없애고 끝 점에 정확히 닿게 한다.
    OutPoints.Last() = End;
}

void UTerPcbTraceWidget::ApplyCorners(const TArray<FVector2D>& InPoints, TArray<FVector2D>& OutPoints) const
{
    OutPoints.Reset();
    const int32 Num = InPoints.Num();
    if (CornerStyle == ETerPcbCornerStyle::Sharp || CornerSize <= 0.0f || Num < 3)
    {
        OutPoints = InPoints;
        return;
    }
    OutPoints.Add(InPoints[0]);
    for (int32 Index = 1; Index + 1 < Num; ++Index)
    {
        const FVector2D& Prev = InPoints[Index - 1];
        const FVector2D& Corner = InPoints[Index];
        const FVector2D& Next = InPoints[Index + 1];
        const double Cut = FMath::Min3(static_cast<double>(CornerSize),
            0.5 * FVector2D::Distance(Prev, Corner), 0.5 * FVector2D::Distance(Corner, Next));
        const FVector2D In = Corner + (Prev - Corner).GetSafeNormal() * Cut;
        const FVector2D Out = Corner + (Next - Corner).GetSafeNormal() * Cut;
        if (CornerStyle == ETerPcbCornerStyle::Chamfer)
        {
            OutPoints.Add(In);
            OutPoints.Add(Out);
            continue;
        }
        // --- 둥글게: In → Out을 꼭짓점을 조절점으로 하는 2차 곡선으로 잇는다.
        constexpr int32 Steps = 6;
        for (int32 Step = 0; Step <= Steps; ++Step)
        {
            const double T = static_cast<double>(Step) / Steps;
            OutPoints.Add(FMath::Lerp(FMath::Lerp(In, Corner, T), FMath::Lerp(Corner, Out, T), T));
        }
    }
    OutPoints.Add(InPoints.Last());
}

void UTerPcbTraceWidget::DrawPolyline(FSlateWindowElementList& OutDrawElements, const int32 LayerId, const FGeometry& Geometry,
    const TArray<FVector2D>& Points, const FLinearColor& InColor, const float InThickness) const
{
    if (Points.Num() < 2 || InColor.A <= 0.0f)
    {
        return;
    }
    if (!bDashed)
    {
        FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geometry.ToPaintGeometry(), Points,
            ESlateDrawEffect::None, InColor, bAntialias, InThickness);
        return;
    }
    // --- 점선: 경로를 따라 Dash Length만큼 그리고 Dash Gap만큼 건너뛴다.
    const double Total = TerPcbTracePrivate::PathLength(Points);
    const double Period = FMath::Max(static_cast<double>(DashLength + DashGap), 1.0);
    for (double From = 0.0; From < Total; From += Period)
    {
        TerPcbTracePrivate::TrimRange(Points, From, FMath::Min(From + DashLength, Total), ShapePoints);
        if (ShapePoints.Num() >= 2)
        {
            FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geometry.ToPaintGeometry(), ShapePoints,
                ESlateDrawEffect::None, InColor, bAntialias, InThickness);
        }
    }
}

void UTerPcbTraceWidget::DrawPin(FSlateWindowElementList& OutDrawElements, const int32 LayerId, const FGeometry& Geometry,
    const FVector2D& Center, const FTerPcbPinStyle& Pin, const FLinearColor& LineColor) const
{
    const double Radius = Pin.Size * 0.5;
    if (Pin.Shape == ETerPcbPinShape::None || Radius <= 0.0)
    {
        return;
    }
    const FLinearColor PinColor = Pin.bUseLineColor ? LineColor : Pin.Color;
    ShapePoints.Reset();
    switch (Pin.Shape)
    {
    case ETerPcbPinShape::Ring:
    case ETerPcbPinShape::Disc:
    {
        // --- 고리: 바깥·안쪽 지름 사이 가운데 원을 고리 폭만큼 두껍게 그린다. 원판은 구멍이 0인 고리다.
        const double Inner = Pin.Shape == ETerPcbPinShape::Ring ? Radius * Pin.HoleRatio : 0.0;
        const double Mid = 0.5 * (Radius + Inner);
        constexpr int32 Sides = 24;
        for (int32 Side = 0; Side <= Sides; ++Side)
        {
            const double Angle = 2.0 * PI * Side / Sides;
            ShapePoints.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Mid);
        }
        FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geometry.ToPaintGeometry(), ShapePoints,
            ESlateDrawEffect::None, PinColor, bAntialias, static_cast<float>(Radius - Inner));
        break;
    }
    case ETerPcbPinShape::Square:
    {
        // --- 굵기 = 길이인 짧은 선이 정사각형이 된다.
        ShapePoints.Add(Center - FVector2D(Radius, 0.0));
        ShapePoints.Add(Center + FVector2D(Radius, 0.0));
        FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geometry.ToPaintGeometry(), ShapePoints,
            ESlateDrawEffect::None, PinColor, false, static_cast<float>(Radius * 2.0));
        break;
    }
    case ETerPcbPinShape::Diamond:
    {
        // --- 45도로 놓인 정사각형. 대각선 길이가 핀 지름이다.
        const double Half = Radius * UE_HALF_SQRT_2;
        const FVector2D Along = FVector2D(1.0, 1.0).GetSafeNormal() * Half;
        ShapePoints.Add(Center - Along);
        ShapePoints.Add(Center + Along);
        FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geometry.ToPaintGeometry(), ShapePoints,
            ESlateDrawEffect::None, PinColor, false, static_cast<float>(Half * 2.0));
        break;
    }
    default:
        break;
    }
}

int32 UTerPcbTraceWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
    const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
    const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    const FVector2D Size = AllottedGeometry.GetLocalSize();
    const FVector2D Start = PointSpace == ETerPcbPointSpace::Normalized ? StartPoint * Size : StartPoint;
    const FVector2D End = PointSpace == ETerPcbPointSpace::Normalized ? EndPoint * Size : EndPoint;
    if (Start.Equals(End, 0.01) || Reveal <= 0.0f)
    {
        return Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
    }
    const FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
    const FLinearColor LineColor = Color * Tint;
    BuildPath(Start, End, PathPoints);
    ApplyCorners(PathPoints, CornerPoints);

    const double StartTrim = StartInset + ((bTrimLineAtPins && bStartPin && StartPin.Shape != ETerPcbPinShape::None) ? StartPin.Size * 0.5 : 0.0);
    const double EndTrim = EndInset + ((bTrimLineAtPins && bEndPin && EndPin.Shape != ETerPcbPinShape::None) ? EndPin.Size * 0.5 : 0.0);
    const int32 Lanes = FMath::Clamp(LaneCount, 1, 16);
    for (int32 Lane = 0; Lane < Lanes; ++Lane)
    {
        // --- 진행 방향 오른쪽이 +법선(화면 아래가 +Y)이다.
        double Offset = 0.0;
        switch (LaneAlign)
        {
        case ETerPcbLaneAlign::Left: Offset = -Lane * LaneSpacing; break;
        case ETerPcbLaneAlign::Right: Offset = Lane * LaneSpacing; break;
        default: Offset = (Lane - 0.5 * (Lanes - 1)) * LaneSpacing; break;
        }
        TerPcbTracePrivate::OffsetPolyline(CornerPoints, Offset, LanePoints);
        const double LaneLength = TerPcbTracePrivate::PathLength(LanePoints);
        const double VisibleEnd = FMath::Min(LaneLength - EndTrim, LaneLength * Reveal);
        TerPcbTracePrivate::TrimRange(LanePoints, StartTrim, VisibleEnd, DrawPoints);
        if (GlowThickness > 0.0f)
        {
            DrawPolyline(OutDrawElements, LayerId, AllottedGeometry, DrawPoints, GlowColor * Tint, GlowThickness);
        }
        DrawPolyline(OutDrawElements, LayerId + 1, AllottedGeometry, DrawPoints, LineColor, Thickness);

        // --- 꺾이는 곳 비아: 지나온 꺾임에만 둔다(모서리 처리 전 꼭짓점 기준).
        if (bBendVias && PathPoints.Num() > 2)
        {
            TerPcbTracePrivate::OffsetPolyline(PathPoints, Offset, ShapePoints);
            TArray<FVector2D, TInlineAllocator<10>> Bends;
            double Walked = 0.0;
            for (int32 Index = 1; Index + 1 < ShapePoints.Num(); ++Index)
            {
                Walked += FVector2D::Distance(ShapePoints[Index - 1], ShapePoints[Index]);
                if (Walked <= LaneLength * Reveal)
                {
                    Bends.Add(ShapePoints[Index]);
                }
            }
            for (const FVector2D& Bend : Bends)
            {
                DrawPin(OutDrawElements, LayerId + 2, AllottedGeometry, Bend, BendVia, LineColor);
            }
        }
        if (bStartPin && LanePoints.Num() > 0)
        {
            DrawPin(OutDrawElements, LayerId + 2, AllottedGeometry, LanePoints[0], StartPin, LineColor);
        }
        if (bEndPin && Reveal >= 1.0f && LanePoints.Num() > 0)
        {
            DrawPin(OutDrawElements, LayerId + 2, AllottedGeometry, LanePoints.Last(), EndPin, LineColor);
        }
    }
    return Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 3, InWidgetStyle, bParentEnabled);
}
