#include "UI/Skill/TerSkillTreeWidget.h"

#include "UI/Skill/TerSkillNodeWidget.h"

// --- 노드·연결선 등장 및 퇴장 -----------------------------
void UTerSkillTreeWidget::SetNodeRenderOpacity(UTerSkillNodeWidget* Node, float Opacity)
{
    if (Node && !FMath::IsNearlyEqual(Node->GetRenderOpacity(), Opacity))
    {
        Node->SetRenderOpacity(Opacity);
    }
}

void UTerSkillTreeWidget::StopLinePresentation()
{
    StopLineOutro();
    StopLineIntro();
}

void UTerSkillTreeWidget::PlayLineIntro(const float StartDelay)
{
    StopLinePresentation();
    if (IsDesignTime() || Entries.IsEmpty())
    {
        bLineIntroPlaying = false;
        return;
    }
    // --- 선마다 짧은 무작위 지연과 길이 차이를 줘 동시에, 그러나 제각각 이어지게 한다.
    FRandomStream Random(FPlatformTime::Cycles());
    LineIntroTiming.SetNum(Entries.Num());
    LineIntroGrowEnd = 0.0f;
    for (FVector2f& Timing : LineIntroTiming)
    {
        const float Delay = Random.FRandRange(0.0f, FMath::Max(LineIntroStagger, 0.0f));
        const float Duration = FMath::Max(LineIntroDuration, 0.0f)
            * (1.0f + Random.FRandRange(-LineIntroDurationJitter, LineIntroDurationJitter));
        Timing = FVector2f(Delay, Duration);
        LineIntroGrowEnd = FMath::Max(LineIntroGrowEnd, Delay + Duration);
    }
    LineIntroElapsed = -FMath::Max(StartDelay, 0.0f);
    bLineIntroPlaying = true;
    NodeIntroOpacities.Reserve(Entries.Num());
    for (const FTerSkillTreeLayoutEntry& Entry : Entries)
    {
        FNodeIntroOpacity& Fade = NodeIntroOpacities.AddDefaulted_GetRef();
        Fade.Node = Entry.Widget.Get();
        Fade.OriginalOpacity = Entry.Widget->GetRenderOpacity();
    }
    ApplyNodeIntroFade();
    Invalidate(EInvalidateWidgetReason::Paint);
}

void UTerSkillTreeWidget::RestoreNodeIntroOpacity()
{
    for (const FNodeIntroOpacity& Fade : NodeIntroOpacities)
    {
        SetNodeRenderOpacity(Fade.Node.Get(), Fade.OriginalOpacity);
    }
    NodeIntroOpacities.Reset();
}

void UTerSkillTreeWidget::StopLineIntro()
{
    if (!bLineIntroPlaying && NodeIntroOpacities.IsEmpty() && LineIntroTiming.IsEmpty())
    {
        return;
    }
    RestoreNodeIntroOpacity();
    bLineIntroPlaying = false;
    LineIntroElapsed = 0.0f;
    LineIntroGrowEnd = 0.0f;
    LineIntroTiming.Reset();
    Invalidate(EInvalidateWidgetReason::Paint);
}

void UTerSkillTreeWidget::ApplyNodeIntroFade()
{
    for (int32 Index = 0; Index < NodeIntroOpacities.Num(); ++Index)
    {
        if (UTerSkillNodeWidget* Node = NodeIntroOpacities[Index].Node.Get())
        {
            const float Alpha = NodeIntroOpacities[Index].OriginalOpacity * GetLineIntroReveal(Index);
            SetNodeRenderOpacity(Node, Alpha);
        }
    }
    if (LineIntroElapsed >= LineIntroGrowEnd)
    {
        RestoreNodeIntroOpacity();
    }
}

void UTerSkillTreeWidget::PlayLineOutro()
{
    if (!NodeOutroStates.IsEmpty())
    {
        return;
    }
    FRandomStream Random(FPlatformTime::Cycles());
    LineOutroElapsed = 0.0f;
    LineOutroEnd = 0.0f;
    LineOutroStartOpacity = GetLineIntroOpacity();
    NodeOutroStates.Reserve(Entries.Num());
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        FNodeOutroState& Exit = NodeOutroStates.AddDefaulted_GetRef();
        Exit.Node = Entries[Index].Widget.Get();
        Exit.StartOpacity = Exit.Node->GetRenderOpacity();
        Exit.OriginalOpacity = NodeIntroOpacities.IsValidIndex(Index)
            ? NodeIntroOpacities[Index].OriginalOpacity : Exit.StartOpacity;
        Exit.LineReveal = GetLineIntroReveal(Index);
        Exit.Delay = Random.FRandRange(0.0f, FMath::Max(LineOutroStagger, 0.0f));
        Exit.Duration = FMath::Max(LineOutroDuration, 0.0f);
        LineOutroEnd = FMath::Max(LineOutroEnd, Exit.Delay + Exit.Duration);
    }
    // --- 등장 중 닫아도 현재 alpha/선 길이에서 시작하고, 원래 opacity는 복구용으로 별도 보존한다.
    NodeIntroOpacities.Reset();
    bLineIntroPlaying = false;
    bLineOutroPlaying = !NodeOutroStates.IsEmpty();
    AdvanceLineOutro(0.0f);
}

float UTerSkillTreeWidget::GetLineOutroFactor(int32 Index) const
{
    if (!NodeOutroStates.IsValidIndex(Index))
    {
        return 1.0f;
    }
    const FNodeOutroState& Exit = NodeOutroStates[Index];
    const float Local = LineOutroElapsed - Exit.Delay;
    if (Local < 0.0f)
    {
        return 1.0f;
    }
    const float Phase = Exit.Duration > 0.0f ? FMath::Clamp(Local / Exit.Duration, 0.0f, 1.0f) : 1.0f;
    if (Phase >= 1.0f)
    {
        return 0.0f;
    }
    const float Wave = 0.5f + 0.5f * FMath::Cos(2.0f * PI * FMath::Max(LineOutroBlinkCount, 0) * Phase);
    return (1.0f - FMath::SmoothStep(0.0f, 1.0f, Phase)) * FMath::Lerp(LineOutroBlinkLow, 1.0f, Wave);
}

float UTerSkillTreeWidget::GetLineOutroOpacity(int32 Index) const
{
    return NodeOutroStates.IsValidIndex(Index) ? LineOutroStartOpacity * GetLineOutroFactor(Index) : 1.0f;
}

float UTerSkillTreeWidget::GetLineOutroReveal(int32 Index) const
{
    return NodeOutroStates.IsValidIndex(Index) ? NodeOutroStates[Index].LineReveal : 1.0f;
}

void UTerSkillTreeWidget::AdvanceLineOutro(float DeltaTime)
{
    if (!bLineOutroPlaying)
    {
        return;
    }
    LineOutroElapsed += FMath::Max(DeltaTime, 0.0f);
    for (int32 Index = 0; Index < NodeOutroStates.Num(); ++Index)
    {
        if (UTerSkillNodeWidget* Node = NodeOutroStates[Index].Node.Get())
        {
            const float Alpha = NodeOutroStates[Index].StartOpacity * GetLineOutroFactor(Index);
            SetNodeRenderOpacity(Node, Alpha);
        }
    }
    bLineOutroPlaying = LineOutroElapsed < LineOutroEnd;
    Invalidate(EInvalidateWidgetReason::Paint);
}

void UTerSkillTreeWidget::StopLineOutro()
{
    if (!bLineOutroPlaying && NodeOutroStates.IsEmpty())
    {
        return;
    }
    for (const FNodeOutroState& Exit : NodeOutroStates)
    {
        SetNodeRenderOpacity(Exit.Node.Get(), Exit.OriginalOpacity);
    }
    NodeOutroStates.Reset();
    bLineOutroPlaying = false;
    LineOutroElapsed = 0.0f;
    LineOutroEnd = 0.0f;
    LineOutroStartOpacity = 1.0f;
    Invalidate(EInvalidateWidgetReason::Paint);
}

float UTerSkillTreeWidget::GetLineIntroReveal(const int32 Index) const
{
    if (!bLineIntroPlaying || !LineIntroTiming.IsValidIndex(Index))
    {
        return 1.0f;
    }
    const FVector2f& Timing = LineIntroTiming[Index];
    const float Progress = Timing.Y > 0.0f
        ? FMath::Clamp((LineIntroElapsed - Timing.X) / Timing.Y, 0.0f, 1.0f)
        : (LineIntroElapsed >= Timing.X ? 1.0f : 0.0f);
    return FMath::InterpEaseOut(0.0f, 1.0f, Progress, LineIntroEaseExponent);
}

float UTerSkillTreeWidget::GetLineIntroOpacity() const
{
    if (!bLineIntroPlaying)
    {
        return 1.0f;
    }
    const float BlinkTime = LineIntroElapsed - LineIntroGrowEnd;
    if (BlinkTime < 0.0f)
    {
        return LineIntroOpacity;
    }
    // --- 1에서 시작해 Blink Low까지 내려갔다 오르기를 Count번 하고 1로 끝난다.
    const float Phase = LineIntroBlinkDuration > 0.0f ? FMath::Clamp(BlinkTime / LineIntroBlinkDuration, 0.0f, 1.0f) : 1.0f;
    const float Wave = 0.5f + 0.5f * FMath::Cos(2.0f * PI * static_cast<float>(FMath::Max(LineIntroBlinkCount, 0)) * Phase);
    return FMath::Lerp(LineIntroBlinkLow, 1.0f, Wave);
}

