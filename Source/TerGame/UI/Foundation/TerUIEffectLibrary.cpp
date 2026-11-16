#include "UI/Foundation/TerUIEffectLibrary.h"

#include "Blueprint/UserWidget.h"

#include "Curves/CurveFloat.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Internationalization/BreakIterator.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElementTypes.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

float UTerUIEffectLibrary::GetScanInfoRowDelay(int32 Row, int32 Seed, float Interval)
{
    FRandomStream Random(Seed);
    return FMath::Max(0, Row) * FMath::Max(0.0f, Interval) * Random.FRandRange(0.6f, 1.4f);
}

float UTerUIEffectLibrary::GetScanInfoBlinkPeriod(float Duration, float Interval)
{
    // 생성과 소멸은 같은 주기 보정을 사용한다. 호출부에서 0초 연출을 먼저 처리한다.
    return FMath::Clamp(Interval,
        FMath::Min(0.06f, Duration * 0.5f), Duration * 0.5f);
}

float UTerUIEffectLibrary::GetTextAppearAlpha(float Age, float Duration, float BlinkInterval)
{
    if (Age < 0.0f)
    {
        return 0.0f;
    }
    if (Duration <= 0.0f || Age >= Duration)
    {
        return 1.0f;
    }
    const float Period = GetScanInfoBlinkPeriod(Duration, BlinkInterval);
    return FMath::Fmod(Age, Period) < Period * 0.5f ? 1.0f : 0.0f;
}

FString UTerUIEffectLibrary::MakeScrambledText(const FString& Text, float Progress,
    const FString& Characters, int32 RevealSeed)
{
    if (Progress >= 1.0f)
    {
        return Text;
    }
    const TArray<FString> Letters = SplitTextCharacters(Text);
    const TArray<FString> RandomLetters = SplitTextCharacters(
        Characters.IsEmpty() ? TEXT("?") : Characters);
    const TArray<float> RestoreProgress = GetGlyphRestoreProgress(Letters, RevealSeed);
    return MakeScrambledText(Letters, RestoreProgress, RandomLetters, Progress);
}

FString UTerUIEffectLibrary::MakeScrambledText(const TArray<FString>& Glyphs,
    const TArray<float>& RestoreProgress, const TArray<FString>& RandomGlyphs, float Progress)
{
    // 원문·복원 순서·문자 목록은 캐시에서 읽고 미복원 자리의 문자만 다시 뽑는다.
    FString Result;
    Result.Reserve(Glyphs.Num());
    for (int32 Index = 0; Index < Glyphs.Num(); ++Index)
    {
        const FString& Letter = Glyphs[Index];
        if (Letter.IsEmpty())
        {
            continue;
        }
        const float RestoreAt = RestoreProgress.IsValidIndex(Index) ? RestoreProgress[Index] : 1.0f;
        if (Progress >= RestoreAt || FChar::IsWhitespace(Letter[0]))
        {
            Result += Letter;
        }
        else
        {
            Result += RandomGlyphs.IsEmpty() ? TEXT("?")
                : RandomGlyphs[FMath::RandRange(0, RandomGlyphs.Num() - 1)];
        }
    }
    return Result;
}

TArray<FString> UTerUIEffectLibrary::SplitTextCharacters(const FString& Text)
{
    const TSharedRef<IBreakIterator> Iterator = FBreakIterator::CreateCharacterBoundaryIterator();
    Iterator->SetString(Text);
    TArray<FString> Letters;
    int32 Start = Iterator->ResetToBeginning();
    for (int32 End = Iterator->MoveToNext(); End != INDEX_NONE; End = Iterator->MoveToNext())
    {
        Letters.Add(Text.Mid(Start, End - Start));
        Start = End;
    }
    return Letters;
}

TArray<float> UTerUIEffectLibrary::GetGlyphRestoreProgress(
    const TArray<FString>& Letters, int32 Seed)
{
    TArray<float> Progress;
    Progress.Init(0.0f, Letters.Num());
    TArray<int32> Order;
    for (int32 Index = 0; Index < Letters.Num(); ++Index)
    {
        if (!Letters[Index].IsEmpty() && !FChar::IsWhitespace(Letters[Index][0]))
        {
            Order.Add(Index);
        }
    }
    FRandomStream Random(Seed);
    for (int32 Index = Order.Num() - 1; Index > 0; --Index)
    {
        Order.Swap(Index, Random.RandRange(0, Index));
    }
    // 무작위 시점의 몰림을 없애고, 첫 글자는 30%에서 마지막 글자는 종료 시점에 복원한다.
    for (int32 Rank = 0; Rank < Order.Num(); ++Rank)
    {
        const float Ratio = float(Rank) / FMath::Max(1, Order.Num() - 1);
        Progress[Order[Rank]] = 0.3f + 0.7f * FMath::Sqrt(Ratio);
    }
    return Progress;
}

float UTerUIEffectLibrary::GetBlinkPulse(float Progress, int32 Count)
{
    // 같은 정규화 시각으로 텍스트/이미지/마커의 점멸을 동기화할 수 있다.
    return 0.5f + 0.5f * FMath::Cos(Progress * FMath::Max(1, Count) * 2.0f * UE_PI);
}

float UTerUIEffectLibrary::EvaluateProgress(const UCurveFloat* Curve, float Time,
    bool bEaseOut)
{
    Time = FMath::Clamp(Time, 0.0f, 1.0f);
    if (Time <= 0.0f || Time >= 1.0f)
    {
        return Time;
    }
    if (Curve)
    {
        return FMath::Clamp(Curve->GetFloatValue(Time), 0.0f, 1.0f);
    }
    return bEaseOut ? FMath::InterpEaseOut(0.0f, 1.0f, Time, 3.0f) : Time;
}

float UTerUIEffectLibrary::EvaluateTimedProgress(const UCurveFloat* Curve, float Time, float Duration)
{
    if (Time < 0.0f)
    {
        return 0.0f;
    }
    if (Duration <= 0.0f || Time >= Duration
        || FMath::IsNearlyEqual(Time, Duration, UE_KINDA_SMALL_NUMBER))
    {
        return 1.0f;
    }
    const float Progress = FMath::Clamp(Time / Duration, 0.0f, 1.0f);
    return Curve ? FMath::Clamp(Curve->GetFloatValue(Progress), 0.0f, 1.0f) : Progress;
}

float UTerUIEffectLibrary::GetToggleBlink(float Progress, int32 Count, bool bStartVisible)
{
    const bool bLit = FMath::Frac(Progress * FMath::Max(1, Count)) < 0.5f;
    return (bStartVisible ? bLit : !bLit) ? 1.0f : 0.0f;
}

void UTerUIEffectLibrary::ApplyOpacity(UWidget* Widget, float Opacity)
{
    if (Widget && Widget->GetRenderOpacity() != Opacity)
    {
        Widget->SetRenderOpacity(Opacity);
    }
}

FTerUIInnerDotFrame UTerUIEffectLibrary::EvaluateInnerDots(
    float Time, const FTerUIInnerDotSettings& Settings)
{
    FTerUIInnerDotFrame Frame;
    const float ExpandDuration = FMath::Max(0.0f, Settings.ExpandDuration);
    Frame.Expansion = ExpandDuration > 0.0f
        ? EvaluateProgress(Settings.ExpansionCurve, Time / ExpandDuration, true) : 1.0f;
    if (Time < 0.0f)
    {
        Frame.Expansion = 0.0f;
        return Frame;
    }
    const float BlinkTime = Time - ExpandDuration;
    const float BlinkDuration = FMath::Max(0.0f, Settings.BlinkDuration);
    const float FadeDuration = FMath::Max(0.0f, Settings.FadeDuration);
    if (BlinkTime >= BlinkDuration)
    {
        Frame.Opacity = FadeDuration > 0.0f
            ? 1.0f - EvaluateProgress(Settings.FadeCurve, (BlinkTime - BlinkDuration) / FadeDuration)
            : 0.0f;
    }
    else if (BlinkTime >= 0.0f)
    {
        Frame.Opacity = Settings.BlinkCurve
            ? FMath::Clamp(Settings.BlinkCurve->GetFloatValue(BlinkTime / BlinkDuration), 0.0f, 1.0f)
            : GetToggleBlink(BlinkTime / FMath::Max(0.01f, Settings.BlinkInterval), 1);
    }
    return Frame;
}

void UTerUIEffectLibrary::BuildDiamondDots(FVector2D Extent, TArray<FVector2D>& Points)
{
    Points.Reset(4);
    Points.Add(FVector2D(0.0, -Extent.Y));
    Points.Add(FVector2D(Extent.X, 0.0));
    Points.Add(FVector2D(0.0, Extent.Y));
    Points.Add(FVector2D(-Extent.X, 0.0));
}

void UTerUIEffectLibrary::BuildLeaderLine(FVector2D Start, FVector2D Bend, FVector2D End,
    float Progress, TArray<FVector2D>& Points)
{
    Points.Reset(3);
    const double FirstLength = FVector2D::Distance(Start, Bend);
    const double SecondLength = FVector2D::Distance(Bend, End);
    const double Distance = (FirstLength + SecondLength) * FMath::Clamp(Progress, 0.0f, 1.0f);
    Points.Add(Start);
    if (Distance < FirstLength && FirstLength > UE_SMALL_NUMBER)
    {
        Points.Add(FMath::Lerp(Start, Bend, Distance / FirstLength));
    }
    else
    {
        Points.Add(Bend);
        Points.Add(SecondLength > UE_SMALL_NUMBER
            ? FMath::Lerp(Bend, End, (Distance - FirstLength) / SecondLength) : End);
    }
}

void UTerUIEffectLibrary::BuildBoxLeaderLine(FVector2D Start, FVector2D BoxMin, FVector2D BoxMax,
    float ElbowLength, float Progress, TArray<FVector2D>& Points)
{
    // 시작점이 박스 중심의 왼쪽이면 왼쪽 측면, 오른쪽이면 오른쪽 측면 중앙에 붙는다.
    const double Direction = Start.X <= (BoxMin.X + BoxMax.X) * 0.5 ? 1.0 : -1.0;
    const FVector2D End(Direction > 0.0 ? BoxMin.X : BoxMax.X, (BoxMin.Y + BoxMax.Y) * 0.5);
    const FVector2D Elbow(End.X - Direction * FMath::Min(FMath::Max(0.0f, ElbowLength),
        FMath::Abs(End.X - Start.X)), End.Y);
    BuildLeaderLine(Start, Elbow, End, Progress, Points);
}

void UTerUIEffectLibrary::MakeStroke(FSlateWindowElementList& DrawElements, int32 Layer,
    const FGeometry& Geometry, const TArray<FVector2D>& Points, const FLinearColor& Color,
    float Thickness)
{
    if (Thickness <= 0.0f)
    {
        return;
    }
    // 성장 0 시점의 선은 모든 점이 같다. 한 구간이라도 길이가 있어야 Slate가 정점을 만든다.
    bool bHasLength = false;
    for (int32 Index = 1; Index < Points.Num() && !bHasLength; ++Index)
    {
        bHasLength = FVector2D::DistSquared(Points[Index - 1], Points[Index])
            > UE_KINDA_SMALL_NUMBER * UE_KINDA_SMALL_NUMBER;
    }
    if (!bHasLength)
    {
        return;
    }
    FSlateDrawElement::MakeLines(DrawElements, Layer, Geometry.ToPaintGeometry(), Points,
        ESlateDrawEffect::None, Color, true, Thickness);
}

void UTerUIEffectLibrary::MakeBoxLeaderLine(FSlateWindowElementList& DrawElements, int32 Layer,
    const FGeometry& Geometry, FVector2D Start, FVector2D BoxMin, FVector2D BoxMax,
    float ElbowLength, float Progress, const FLinearColor& Color, float Thickness,
    TArray<FVector2D>& Points)
{
    BuildBoxLeaderLine(Start, BoxMin, BoxMax, ElbowLength, Progress, Points);
    MakeStroke(DrawElements, Layer, Geometry, Points, Color, Thickness);
}

FVector2D UTerUIEffectLibrary::GetMarkerPerimeterPoint(double Distance, const FBox2D& Bounds)
{
    const FVector2D Size = Bounds.GetSize();
    const double Perimeter = 2.0 * (Size.X + Size.Y);
    if (Perimeter <= UE_SMALL_NUMBER)
    {
        return Bounds.Min;
    }
    Distance = FMath::Fmod(Distance, Perimeter);
    if (Distance < 0.0)
    {
        Distance += Perimeter;
    }
    if (Distance <= Size.X)
    {
        return Bounds.Min + FVector2D(Distance, 0.0);
    }
    Distance -= Size.X;
    if (Distance <= Size.Y)
    {
        return FVector2D(Bounds.Max.X, Bounds.Min.Y + Distance);
    }
    Distance -= Size.Y;
    if (Distance <= Size.X)
    {
        return Bounds.Max - FVector2D(Distance, 0.0);
    }
    return FVector2D(Bounds.Min.X, Bounds.Max.Y - (Distance - Size.X));
}

void UTerUIEffectLibrary::BuildCornerStroke(FVector2D Min, FVector2D Max, int32 Corner,
    float Length, float Growth, float Erase, TArray<FVector2D>& Points)
{
    Points.Reset(6);
    const FVector2D Size = Max - Min;
    if (Corner < 0 || Corner >= 4 || Size.GetMin() <= 0.0 || Erase >= 1.0f)
    {
        return;
    }
    const FBox2D Bounds(Min, Max);
    const double Perimeter = 2.0 * (Size.X + Size.Y);
    const double Corners[] = {0.0, Size.X, Size.X + Size.Y, 2.0 * Size.X + Size.Y};
    const double SafeLength = FMath::Clamp<double>(Length, 0.0, Size.GetMin() * 0.5);
    const double SafeGrowth = FMath::Clamp(Growth, 0.0f, 1.0f);
    const double SafeErase = FMath::Clamp(Erase, 0.0f, 1.0f);
    const double Start = Corners[Corner] - SafeLength * SafeGrowth + SafeErase * SafeLength * 3.0;
    const double End = Start + 2.0 * SafeLength * SafeGrowth * (1.0 - SafeErase);
    Points.Add(GetMarkerPerimeterPoint(Start, Bounds));
    for (int32 Cycle = -1; Cycle <= 1; ++Cycle)
    {
        for (double Position : Corners)
        {
            const double Boundary = Position + Cycle * Perimeter;
            if (Boundary > Start && Boundary < End)
            {
                Points.Add(GetMarkerPerimeterPoint(Boundary, Bounds));
            }
        }
    }
    Points.Add(GetMarkerPerimeterPoint(End, Bounds));
}

void UTerUIEffectLibrary::MakeSpacedText(FSlateWindowElementList& DrawElements, int32 Layer,
    const FGeometry& Geometry, FVector2D Position, const FString& Text,
    const FSlateFontInfo& Font, const FLinearColor& Color)
{
    // UE 5.8 MakeText는 공백이 다른 폰트 아틀라스 페이지에 있으면 인덱스 0개 배치를 만들어
    // SlateRHI check(NumIndices > 0)로 크래시한다. 공백은 측정 오프셋으로만 반영한다.
    const TSharedRef<FSlateFontMeasure> Measure =
        FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    int32 WordStart = INDEX_NONE;
    for (int32 Index = 0; Index <= Text.Len(); ++Index)
    {
        const bool bBreak = Index == Text.Len() || FChar::IsWhitespace(Text[Index]);
        if (!bBreak && WordStart == INDEX_NONE)
        {
            WordStart = Index;
        }
        else if (bBreak && WordStart != INDEX_NONE)
        {
            const FString Word = Text.Mid(WordStart, Index - WordStart);
            const double OffsetX = WordStart > 0 ? Measure->Measure(Text.Left(WordStart), Font).X : 0.0;
            FSlateDrawElement::MakeText(DrawElements, Layer,
                Geometry.ToPaintGeometry(Measure->Measure(Word, Font),
                    FSlateLayoutTransform(Position + FVector2D(OffsetX, 0.0))),
                Word, Font, ESlateDrawEffect::None, Color);
            WordStart = INDEX_NONE;
        }
    }
}

void UTerUIEffectLibrary::MakeCornerStroke(FSlateWindowElementList& DrawElements, int32 Layer,
    const FGeometry& Geometry, FVector2D Min, FVector2D Max, int32 Corner, float Length,
    float Growth, float Erase, const FLinearColor& Color, float Thickness,
    TArray<FVector2D>& Points)
{
    BuildCornerStroke(Min, Max, Corner, Length, Growth, Erase, Points);
    MakeStroke(DrawElements, Layer, Geometry, Points, Color, Thickness);
}

float UTerUIEffectLibrary::GetCornerScanInnerExpandDuration(const FTerUICornerScanSettings& Settings)
{
    return FMath::Clamp(Settings.InnerExpandDuration, 0.0f,
        FMath::Max(0.01f, Settings.GrowDuration) * 0.95f);
}

float UTerUIEffectLibrary::GetCornerScanAppearDuration(const FTerUICornerScanSettings& Settings)
{
    const float DotEnd = FMath::Max(0.0f, Settings.DotDuration);
    const float InnerEnd = DotEnd + GetCornerScanInnerExpandDuration(Settings)
        + FMath::Max(0.0f, Settings.InnerBlinkDuration) + FMath::Max(0.0f, Settings.InnerFadeDuration);
    return FMath::Max(InnerEnd, DotEnd + FMath::Max(0.01f, Settings.GrowDuration));
}

void UTerUIEffectLibrary::MakeCornerScan(FSlateWindowElementList& DrawElements, int32 Layer,
    const FGeometry& Geometry, const FBox2D& CornerBounds, const FBox2D& InnerBounds,
    const FTerUICornerScanSettings& Settings, float Elapsed, const FLinearColor& InColor,
    float Thickness, TArray<FVector2D>& Points, const float* CornerErase)
{
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const FVector2D Size = CornerBounds.bIsValid ? CornerBounds.GetSize() : FVector2D::ZeroVector;
    const double Length = FMath::Min(FMath::Max(0.0f, Settings.CornerLength) / Scale,
        FMath::Min(Size.X, Size.Y) * 0.5);
    const double DotSize = FMath::Max(0.0f, Settings.DotSize) / Scale;
    FLinearColor Color = InColor;
    const float GrowthTime = Elapsed - FMath::Max(0.0f, Settings.DotDuration);
    const float Growth = EvaluateProgress(Settings.GrowthCurve,
        GrowthTime / FMath::Max(0.01f, Settings.GrowDuration), true);
    const float DotTime = FMath::Clamp(Elapsed
        / FMath::Max(UE_SMALL_NUMBER, Settings.DotDuration), 0.0f, 1.0f);
    const float DotOpacity = Settings.DotOpacityCurve
        ? FMath::Clamp(Settings.DotOpacityCurve->GetFloatValue(DotTime), 0.0f, 1.0f) : 1.0f;
    const double Corners[] = { 0.0, Size.X, Size.X + Size.Y, 2.0 * Size.X + Size.Y };
    const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
    for (int32 Index = 0; CornerBounds.bIsValid && Index < 4; ++Index)
    {
        if (GrowthTime < 0.0f)
        {
            FSlateDrawElement::MakeBox(DrawElements, Layer,
                Geometry.ToPaintGeometry(FVector2D(DotSize), FSlateLayoutTransform(
                    GetMarkerPerimeterPoint(Corners[Index], CornerBounds) - FVector2D(DotSize * 0.5))),
                Brush, ESlateDrawEffect::None, Color * FLinearColor(1, 1, 1, DotOpacity));
            continue;
        }
        const float Erase = CornerErase ? CornerErase[Index] : 0.0f;
        if (Erase >= 1.0f) continue;
        FLinearColor StrokeColor = Color;
        // Slate AA의 최소 필터 폭은 유지하고 1px 미만 두께는 픽셀 커버리지로 반영한다.
        StrokeColor.A *= FMath::Min(Thickness, 1.0f);
        MakeCornerStroke(DrawElements, Layer, Geometry, CornerBounds.Min, CornerBounds.Max, Index,
            Length, Growth, Erase, StrokeColor, FMath::Max(Thickness, 1.0f) / Scale, Points);
    }
    FTerUIInnerDotSettings DotSettings;
    DotSettings.ExpandDuration = GetCornerScanInnerExpandDuration(Settings);
    DotSettings.BlinkDuration = Settings.InnerBlinkDuration;
    DotSettings.FadeDuration = Settings.InnerFadeDuration;
    DotSettings.BlinkInterval = Settings.BlinkInterval;
    DotSettings.ExpansionCurve = Settings.InnerExpansionCurve;
    DotSettings.BlinkCurve = Settings.InnerBlinkCurve;
    DotSettings.FadeCurve = Settings.InnerFadeCurve;
    const FTerUIInnerDotFrame Dots = EvaluateInnerDots(GrowthTime, DotSettings);
    float Alpha = Dots.Opacity;
    if (GrowthTime < 0.0f) Alpha *= DotOpacity;
    if (Alpha <= 0.0f || !InnerBounds.bIsValid) return;
    Color.A *= Alpha;
    // 반경의 상한을 두지 않아 내부 점이 기준 영역 밖까지 확장될 수 있다.
    const FVector2D Extent = InnerBounds.GetSize() * 0.5
        * FMath::Lerp(FMath::Max(0.0f, Settings.InnerStartRatio),
            FMath::Max(0.0f, Settings.InnerEndRatio), Dots.Expansion);
    const FVector2D Center = InnerBounds.GetCenter();
    BuildDiamondDots(Extent, Points);
    for (const FVector2D& Offset : Points)
    {
        FSlateDrawElement::MakeBox(DrawElements, Layer,
            Geometry.ToPaintGeometry(FVector2D(DotSize),
                FSlateLayoutTransform(Center + Offset - FVector2D(DotSize * 0.5))),
            Brush, ESlateDrawEffect::None, Color);
    }
}

FTerUITextDecodeCache UTerUIEffectLibrary::PrepareTextDecode(
    const FString& Text, const FString& Characters, int32 RevealSeed)
{
    FTerUITextDecodeCache Cache;
    Cache.Glyphs = SplitTextCharacters(Text);
    Cache.RandomGlyphs = SplitTextCharacters(Characters.IsEmpty() ? TEXT("?") : Characters);
    Cache.RestoreProgress = GetGlyphRestoreProgress(Cache.Glyphs, RevealSeed);
    return Cache;
}

FString UTerUIEffectLibrary::EvaluateTextDecode(const FTerUITextDecodeCache& Cache, float Progress)
{
    return MakeScrambledText(Cache.Glyphs, Cache.RestoreProgress, Cache.RandomGlyphs, Progress);
}

void UTerUIEffectLibrary::RevealWidgetText(UUserWidget* Host, UTextBlock* Text,
    const FTerUITextRevealSettings& Settings, float Delay)
{
    if (Host && Text && !Host->IsDesignTime())
    {
        Host->GetOrAddExtension<UTerUITextRevealExtension>().Play(Text, Settings, Delay);
    }
}
