#include "UI/Skill/TerSkillScreenWidget.h"

#include "Components/Image.h"
#include "Curves/CurveFloat.h"
#include "Engine/GameInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/Skill/TerSkillTreeWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"

// --- 화면 열기·닫기 시간축 -----------------------------
float UTerSkillScreenWidget::GetTransitionLength() const
{
    const float ContentEnd = FMath::Max(GetBackdropBaseEnd(), GetBackdropContentStart() + ContentDuration);
    const float GridEnd = FMath::Max(GetBackdropLineStart() + LineDuration, GetBackdropGridEnd() + DotBlinkDuration);
    return FMath::Max3(ContentEnd, GridEnd, GetRingRevealEnd());
}

float UTerSkillScreenWidget::GetRingRevealEnd() const
{
    const float Start = GetRingRevealStart();
    float End = Start;
    for (const FBackdropRevealRuntime& Group : RingRevealWidgets)
    {
        End = FMath::Max(End, Start + Group.Delay + Group.Duration);
    }
    return End;
}

void UTerSkillScreenWidget::StartTreeExit()
{
    bTreeExitStarted = true;
    if (SkillTree)
    {
        SkillTree->PlayLineOutro();
    }
}

void UTerSkillScreenWidget::TickTransition(const float DeltaTime)
{
    if (!bTransitionPlaying)
    {
        return;
    }
    const float Length = GetTransitionLength();
    TransitionTime = FMath::Clamp(TransitionTime + DeltaTime * (bClosing ? -CloseSpeed : 1.0f), 0.0f, Length);
    if (bClosing && !bTreeExitStarted && TransitionTime <= GetRingRevealEnd())
    {
        StartTreeExit();
    }
    if (bClosing && bTreeExitStarted && SkillTree)
    {
        SkillTree->AdvanceLineOutro(DeltaTime * CloseSpeed);
    }
    ApplyTransition(TransitionTime);
    if (bClosing && TransitionTime <= 0.0f && (!SkillTree || !SkillTree->IsLineOutroPlaying()))
    {
        bTransitionPlaying = false;
        bClosing = false;

        UGameInstance* GameInstance = GetGameInstance();
        if (UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr)
        {
            Manager->ForgetExtensionWidget(this);
        }
        DeactivateWidget();
    }
    else if (!bClosing && TransitionTime >= Length)
    {
        bTransitionPlaying = false;
    }
}

void UTerSkillScreenWidget::ApplyTransition(const float Time)
{
    static const FName ProgressName(TEXT("Progress"));
    static const FName LineProgressName(TEXT("LineProgress"));
    static const FName DotProgressName(TEXT("DotProgress"));
    // --- 참조 배경 면은 실제 헥사 Progress0.85~1 구간에 겹쳐 켠다. 링은 별도로 숨긴다.
    const float HexProgress = FMath::Clamp(BackdropPhase(Time, HexDelay, HexDuration, HexCurve), 0.0f, 1.0f);
    const float FadeStart = FMath::Clamp(BackdropFadeStartProgress, 0.0f, 1.0f);
    const float ReferenceFade = BackdropPhase(HexProgress, FadeStart, 1.0f - FadeStart);
    const float ReferenceAlpha = BaseCurve && ReferenceFade > 0.0f && ReferenceFade < 1.0f
        ? FMath::Clamp(BaseCurve->GetFloatValue(ReferenceFade), 0.0f, 1.0f) : FMath::SmoothStep(0.0f, 1.0f, ReferenceFade);
    const float BaseStart = HexDelay + HexDuration + BaseDelay;
    const float BaseAlpha = BackdropBackground.IsValid() ? ReferenceAlpha
        : (BaseCurve ? BackdropPhase(Time, BaseStart, BaseDuration, BaseCurve) : FMath::SmoothStep(0.0f, 1.0f, BackdropPhase(Time, BaseStart, BaseDuration)));
    if (Background_Base)
    {
        SetBackdropOpacity(Background_Base, BackdropBackground.IsValid() ? 0.0f : FMath::Clamp(BaseAlpha, 0.0f, 1.0f));
    }
    // --- 육각 유리: 하단 중앙에서 퍼져 배경을 채운다(0→1). 시작 전, 그리고 바탕이 완전히 덮은 뒤에는 접어서 그리지 않는다.
    if (HexTransition)
    {
        const bool bHexVisible = HexProgress > 0.0f && BaseAlpha < 1.0f;
        HexTransition->SetVisibility(bHexVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (!HexMID && bHexVisible)
        {
            HexMID = HexTransition->GetDynamicMaterial();
        }
        if (HexMID)
        {
            HexMID->SetScalarParameterValue(ProgressName, HexProgress);
        }
    }
    // --- 그리드: 라인과 점이 각자의 시간에 차오른다.
    if (UMaterialInstanceDynamic* GridMID = GetBackgroundMID())
    {
        GridMID->SetScalarParameterValue(LineProgressName, BackdropPhase(Time, GetBackdropLineStart(), LineDuration, LineCurve));
        GridMID->SetScalarParameterValue(DotProgressName, BackdropPhase(Time, GetBackdropDotStart(), DotDuration, DotCurve));
        // --- 원근 라인은 깜빡이지 않는다. 점만 독립 DotOpacity로 블링크한다.
        static const FName DotOpacityName(TEXT("DotOpacity"));
        const float DotBlinkStart = GetBackdropGridEnd();
        const float DotOpacity = (Time >= GetBackdropDotStart() + DotDuration ? 1.0f : DotProgressOpacity)
            * BackdropBlink(Time - DotBlinkStart, DotBlinkDuration, DotBlinkCount, DotBlinkLow);
        GridMID->SetScalarParameterValue(DotOpacityName, DotOpacity);
    }
    ApplyBackdropEntrance(Time, BaseAlpha);
    if (ViewportOverlay)
    {
        // --- 노드/선 퇴장 도중 부모가 먼저 투명해지지 않도록 기다린다.
        const bool bWaitForTree = bClosing && SkillTree && (!bTreeExitStarted || SkillTree->IsLineOutroPlaying());
        ViewportOverlay->SetRenderOpacity(bWaitForTree ? CloseContentOpacity
            : FMath::Clamp(BackdropPhase(Time, GetBackdropContentStart(), ContentDuration, ContentCurve), 0.0f, 1.0f));
    }
}

