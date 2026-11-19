#include "UI/Skill/TerSkillScreenWidget.h"

#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/RetainerBox.h"
#include "Curves/CurveFloat.h"
#include "Materials/MaterialInterface.h"

float UTerSkillScreenWidget::BackdropPhase(float Time, float Delay, float Duration, const UCurveFloat* Curve)
{
    const float Alpha = Duration > 0.0f ? FMath::Clamp((Time - Delay) / Duration, 0.0f, 1.0f) : (Time >= Delay ? 1.0f : 0.0f);
    return Curve && Alpha > 0.0f && Alpha < 1.0f ? Curve->GetFloatValue(Alpha) : Alpha;
}

float UTerSkillScreenWidget::BackdropBlink(float Time, float Duration, int32 Count, float Low)
{
    if (Time < 0.0f || Time >= Duration || Duration <= 0.0f)
    {
        return 1.0f;
    }
    const float Wave = 0.5f + 0.5f * FMath::Cos(2.0f * PI * FMath::Max(Count, 0) * Time / Duration);
    return FMath::Lerp(FMath::Clamp(Low, 0.0f, 1.0f), 1.0f, Wave);
}

void UTerSkillScreenWidget::SetBackdropOpacity(UWidget* Widget, float Opacity)
{
    if (Widget && !FMath::IsNearlyEqual(Widget->GetRenderOpacity(), Opacity))
    {
        Widget->SetRenderOpacity(Opacity);
    }
}

float UTerSkillScreenWidget::GetBackdropBaseEnd() const
{
    return HexDelay + HexDuration + (BackdropBackground.IsValid() ? 0.0f : BaseDelay + BaseDuration);
}

float UTerSkillScreenWidget::GetBackdropLineStart() const
{
    return FMath::Max(LineDelay, GetBackdropBaseEnd());
}

float UTerSkillScreenWidget::GetBackdropDotStart() const
{
    return FMath::Max(DotDelay, GetBackdropBaseEnd());
}

float UTerSkillScreenWidget::GetBackdropGridEnd() const
{
    return FMath::Max(GetBackdropLineStart() + LineDuration, GetBackdropDotStart() + DotDuration);
}

float UTerSkillScreenWidget::GetBackdropContentStart() const
{
    return FMath::Max(ContentDelay, GetBackdropBaseEnd());
}

float UTerSkillScreenWidget::GetRingRevealStart() const
{
    return GetBackdropBaseEnd() + RingRevealDelay;
}

void UTerSkillScreenWidget::InitializeBackdrop()
{
    RestoreBackdrop();
    UUserWidget* Artwork = LogoProjection ? Cast<UUserWidget>(LogoProjection->GetContent()) : nullptr;
    if (!Artwork)
    {
        return;
    }
    bBackdropInitialized = true;
    BackdropGridOriginalOpacity = Background_Grid ? Background_Grid->GetRenderOpacity() : 1.0f;
    BackdropLegacyOriginalOpacity = Background_Base ? Background_Base->GetRenderOpacity() : 1.0f;
    BackdropBackground = Artwork->GetWidgetFromName(BackdropBackgroundName);
    if (BackdropBackground.IsValid())
    {
        BackdropOriginalOpacity = BackdropBackground->GetRenderOpacity();
    }
    for (const FName Name : BackdropLineNames)
    {
        if (UWidget* Widget = Artwork->GetWidgetFromName(Name))
        {
            FBackdropRevealRuntime& Entry = BackdropLines.AddDefaulted_GetRef();
            Entry.Widget = Widget;
            Entry.OriginalOpacity = Widget->GetRenderOpacity();
        }
    }
    for (const FName Name : BackdropDotNames)
    {
        if (UWidget* Widget = Artwork->GetWidgetFromName(Name))
        {
            FBackdropRevealRuntime& Entry = BackdropDots.AddDefaulted_GetRef();
            Entry.Widget = Widget;
            Entry.OriginalOpacity = Widget->GetRenderOpacity();
        }
    }
    BackdropRingProjection = Artwork->GetWidgetFromName(LogoProjectionRetainerName);
    if (BackdropRingProjection.IsValid())
    {
        BackdropRingOriginalOpacity = BackdropRingProjection->GetRenderOpacity();
    }
    if (UPanelWidget* Groups = Cast<UPanelWidget>(Artwork->GetWidgetFromName(RingGroupContainerName)))
    {
        TArray<int32, TInlineAllocator<16>> StartOrder;
        for (int32 Index = 0; Index < Groups->GetChildrenCount(); ++Index)
        {
            StartOrder.Add(Index);
        }
        if (bRandomizeRingRevealOrder && StartOrder.Num() > 1)
        {
            // --- UI 전용 난수열로 시작 슬롯만 섞는다. WBP 배치나 게임 난수 상태는 바꾸지 않는다.
            FRandomStream Random(static_cast<int32>(FPlatformTime::Cycles()));
            for (int32 Index = StartOrder.Num() - 1; Index > 0; --Index)
            {
                StartOrder.Swap(Index, Random.RandRange(0, Index));
            }
            bool bOriginalOrder = true;
            for (int32 Index = 0; Index < StartOrder.Num(); ++Index)
            {
                bOriginalOrder &= StartOrder[Index] == Index;
            }
            if (bOriginalOrder)
            {
                StartOrder.Swap(0, StartOrder.Num() - 1);
            }
        }
        for (int32 Index = 0; Index < Groups->GetChildrenCount(); ++Index)
        {
            UWidget* Widget = Groups->GetChildAt(Index);
            FBackdropRevealRuntime& Entry = RingRevealWidgets.AddDefaulted_GetRef();
            Entry.Widget = Widget;
            Entry.OriginalOpacity = Widget->GetRenderOpacity();
            Entry.Delay = StartOrder[Index] * RingRevealStagger;
            Entry.Duration = RingRevealDuration;
            Entry.BlinkCount = RingRevealBlinkCount;
            for (const FTerSkillRingReveal& Override : RingRevealOverrides)
            {
                if (Override.WidgetName == Widget->GetFName())
                {
                    Entry.Delay = FMath::Max(Override.Delay, 0.0f);
                    Entry.Duration = FMath::Max(Override.Duration, 0.0f);
                    Entry.BlinkCount = Override.BlinkCount;
                    break;
                }
            }
        }
    }
    LearnSpinImage = Cast<UImage>(Artwork->GetWidgetFromName(LearnSpinImageName));
    if (LearnSpinImage.IsValid())
    {
        SpinOriginalAngle = LearnSpinImage->GetRenderTransform().Angle;
        if (const UMaterialInterface* Material = Cast<UMaterialInterface>(LearnSpinImage->GetBrush().GetResourceObject()))
        {
            Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Spin")), SpinBaseSpeed);
        }
    }
}

void UTerSkillScreenWidget::RestoreBackdrop()
{
    if (bBackdropInitialized)
    {
        SetBackdropOpacity(Background_Grid, BackdropGridOriginalOpacity);
        SetBackdropOpacity(Background_Base, BackdropLegacyOriginalOpacity);
    }
    bBackdropInitialized = false;
    SetBackdropOpacity(BackdropBackground.Get(), BackdropOriginalOpacity);
    SetBackdropOpacity(BackdropRingProjection.Get(), BackdropRingOriginalOpacity);
    for (const FBackdropRevealRuntime& Entry : BackdropLines)
    {
        SetBackdropOpacity(Entry.Widget.Get(), Entry.OriginalOpacity);
    }
    for (const FBackdropRevealRuntime& Entry : BackdropDots)
    {
        SetBackdropOpacity(Entry.Widget.Get(), Entry.OriginalOpacity);
    }
    for (const FBackdropRevealRuntime& Entry : RingRevealWidgets)
    {
        SetBackdropOpacity(Entry.Widget.Get(), Entry.OriginalOpacity);
    }
    if (LearnSpinImage.IsValid())
    {
        LearnSpinImage->SetRenderTransformAngle(SpinOriginalAngle);
    }
    LearnSpinImage.Reset();
    BackdropBackground.Reset();
    BackdropRingProjection.Reset();
    RingRevealWidgets.Reset();
    BackdropLines.Reset();
    BackdropDots.Reset();
    bLearnSpinPlaying = false;
    SpinOffset = 0.0f;
    SpinBaseSpeed = 0.0f;
    SpinIntegral.Reset();
}

void UTerSkillScreenWidget::ApplyBackdropEntrance(float Time, float BaseAlpha)
{
    SetBackdropOpacity(BackdropBackground.Get(), BackdropOriginalOpacity * FMath::Clamp(BaseAlpha, 0.0f, 1.0f));
    SetBackdropOpacity(BackdropRingProjection.Get(), Time >= GetRingRevealStart() ? BackdropRingOriginalOpacity : 0.0f);
    const float GridEnd = GetBackdropGridEnd();
    const float Blink = BackdropBlink(Time - GridEnd, DotBlinkDuration, DotBlinkCount, DotBlinkLow);
    if (Background_Grid)
    {
        SetBackdropOpacity(Background_Grid, BackdropGridOriginalOpacity * FMath::Clamp(BaseAlpha, 0.0f, 1.0f));
    }
    const float LinePhase = FMath::Clamp(BackdropPhase(Time, GetBackdropLineStart(), LineDuration, LineCurve), 0.0f, 1.0f);
    const float DotPhase = FMath::Clamp(BackdropPhase(Time, GetBackdropDotStart(), DotDuration, DotCurve), 0.0f, 1.0f);
    for (const FBackdropRevealRuntime& Entry : BackdropLines)
    {
        SetBackdropOpacity(Entry.Widget.Get(), Entry.OriginalOpacity * LinePhase);
    }
    for (const FBackdropRevealRuntime& Entry : BackdropDots)
    {
        SetBackdropOpacity(Entry.Widget.Get(), Entry.OriginalOpacity * DotPhase * Blink);
    }
    for (const FBackdropRevealRuntime& Entry : RingRevealWidgets)
    {
        const float Local = Time - GetRingRevealStart() - Entry.Delay;
        const float Phase = BackdropPhase(Local, 0.0f, Entry.Duration);
        SetBackdropOpacity(Entry.Widget.Get(), Entry.OriginalOpacity * Phase
            * BackdropBlink(Local, Entry.Duration, Entry.BlinkCount, RingRevealBlinkLow));
    }
}

void UTerSkillScreenWidget::StartLearnSpin()
{
    if (!LearnSpinImage.IsValid() || LearnSpinDuration <= 0.0f || LearnSpinTurns <= 0.0f)
    {
        return;
    }
    SpinStartOffset = SpinOffset;
    SpinElapsed = 0.0f;
    ActiveSpinDuration = LearnSpinDuration;
    ActiveSpinTurns = LearnSpinTurns;
    // --- 속도 곡선의 면적을 한 번 계산한다. 프레임 간격과 곡선 높이에 관계없이 지정 회전 수를 유지한다.
    constexpr int32 Samples = 128;
    SpinIntegral.SetNumUninitialized(Samples + 1);
    SpinIntegral[0] = 0.0f;
    const UCurveFloat* Curve = LearnSpinSpeedCurve.Get();
    float Previous = Curve ? FMath::Max(Curve->GetFloatValue(0.0f), 0.0f) : 3.0f;
    for (int32 Index = 1; Index <= Samples; ++Index)
    {
        const float Time = static_cast<float>(Index) / Samples;
        const float Speed = Curve ? FMath::Max(Curve->GetFloatValue(Time), 0.0f) : 3.0f * FMath::Square(1.0f - Time);
        SpinIntegral[Index] = SpinIntegral[Index - 1] + (Previous + Speed) * 0.5f / Samples;
        Previous = Speed;
    }
    const float Total = SpinIntegral.Last();
    for (int32 Index = 1; Index <= Samples; ++Index)
    {
        SpinIntegral[Index] = Total > KINDA_SMALL_NUMBER ? SpinIntegral[Index] / Total : static_cast<float>(Index) / Samples;
    }
    bLearnSpinPlaying = true;
}

void UTerSkillScreenWidget::TickLearnSpin(float DeltaTime)
{
    if (!bLearnSpinPlaying || !LearnSpinImage.IsValid())
    {
        return;
    }
    SpinElapsed = FMath::Min(SpinElapsed + DeltaTime, ActiveSpinDuration);
    const float Phase = SpinElapsed / ActiveSpinDuration;
    const float Sample = Phase * (SpinIntegral.Num() - 1);
    const int32 Index = FMath::Min(FMath::FloorToInt(Sample), SpinIntegral.Num() - 2);
    const float Turns = FMath::Lerp(SpinIntegral[Index], SpinIntegral[Index + 1], Sample - Index);
    // --- 머티리얼의 RealTime 기반 느린 회전은 유지하고, 빠른 구간에 더해진 기본 회전량만 상쇄한다.
    SpinOffset = SpinStartOffset + 360.0f * ActiveSpinTurns * Turns - SpinBaseSpeed * SpinElapsed;
    LearnSpinImage->SetRenderTransformAngle(SpinOriginalAngle + FMath::Fmod(SpinOffset, 360.0f));
    if (Phase >= 1.0f)
    {
        bLearnSpinPlaying = false;
        SpinOffset = FMath::Fmod(SpinOffset, 360.0f);
    }
}
