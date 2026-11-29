#include "UI/Foundation/TerGlitchBreakBox.h"

#include "Components/ProgressBar.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"

#define LOCTEXT_NAMESPACE "TerGlitchBreakBox"

namespace TerGlitchBreak
{
    static const FName BreakTime(TEXT("BreakTime"));
    static const FName Seed(TEXT("Seed"));
    static const FName EnableFlash(TEXT("EnableFlash"));
    static const FName EnableSlice(TEXT("EnableSlice"));
    static const FName EnableCRT(TEXT("EnableCRT"));
    static const FName FlashDuration(TEXT("FlashDuration"));
    static const FName GlitchDuration(TEXT("GlitchDuration"));
    static const FName CRTDuration(TEXT("CRTDuration"));
    static const FName Intensity(TEXT("Intensity"));
}

UTerGlitchBreakBox::UTerGlitchBreakBox(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    // 평소에는 자식을 그대로 그리고, 켜진 동안에는 요청한 한 장만 렌더 타깃에 남긴다.
    SetRetainRendering(false);
    InitRenderOnInvalidation(false);
    InitRenderOnPhase(false);
    InitPhase(0);
    InitPhaseCount(1);
}

float UTerGlitchBreakBox::GetBreakTotalDuration() const
{
    return (bEnableFlash ? FlashDuration : 0.0f) + GlitchDuration + (bEnableCRTOff ? CRTOffDuration : 0.0f);
}

void UTerGlitchBreakBox::PlayBreak()
{
    if (bBroken) return;
    bBroken = true;
    bHidden = false;
    BreakElapsed = 0.0f;
    SavedRenderOpacity = GetRenderOpacity();

    SetRetainRendering(true);
    RequestRender();
    if (UMaterialInstanceDynamic* Material = GetEffectMaterial())
    {
        Material->SetScalarParameterValue(TerGlitchBreak::Seed, FMath::FRandRange(0.0f, 100.0f));
        Material->SetScalarParameterValue(TerGlitchBreak::EnableFlash, bEnableFlash ? 1.0f : 0.0f);
        Material->SetScalarParameterValue(TerGlitchBreak::EnableSlice, bEnableSlice ? 1.0f : 0.0f);
        Material->SetScalarParameterValue(TerGlitchBreak::EnableCRT, bEnableCRTOff ? 1.0f : 0.0f);
        Material->SetScalarParameterValue(TerGlitchBreak::FlashDuration, FlashDuration);
        Material->SetScalarParameterValue(TerGlitchBreak::GlitchDuration, GlitchDuration);
        Material->SetScalarParameterValue(TerGlitchBreak::CRTDuration, CRTOffDuration);
        Material->SetScalarParameterValue(TerGlitchBreak::Intensity, GlitchIntensity);
    }
    SetBreakTime(0.0f);

    StopTicker();
    TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,
        [this](float DeltaTime) { return TickBreak(DeltaTime); }));
}

bool UTerGlitchBreakBox::TickBreak(float)
{
    // HUD 시간 기준이라 일시정지 중에는 연출도 멈춘다.
    BreakElapsed += UTerHUDAnimationLibrary::GetHUDDeltaSeconds(this);
    if (BreakElapsed < GetBreakTotalDuration())
    {
        SetBreakTime(BreakElapsed);
        // 브라운관 꺼짐은 위젯 프레임 전체를 접는다. 세로로 가는 선까지 누른 뒤 가로로 점까지 줄인다.
        const float CRTStart = (bEnableFlash ? FlashDuration : 0.0f) + GlitchDuration;
        if (bEnableCRTOff && BreakElapsed >= CRTStart)
        {
            const float Q = FMath::Clamp((BreakElapsed - CRTStart) / CRTOffDuration, 0.0f, 1.0f);
            const float U = Q < 0.45f ? Q / 0.45f : (Q - 0.45f) / 0.55f;
            const float ScaleY = Q < 0.45f ? FMath::Max(0.07f, 1.0f - U * U) : 0.07f;
            const float ScaleX = Q < 0.45f ? 1.0f : FMath::Max(0.0f, 1.0f - U * U);
            SetRenderScale(FVector2D(ScaleX, ScaleY));
        }
        return true;
    }
    SetRenderScale(FVector2D(1.0, 1.0));
    if (bHideContentAfterBreak)
    {
        bHidden = true;
        SetRenderOpacity(0.0f);
    }
    SetRetainRendering(false);
    TickerHandle.Reset();
    return false;
}

void UTerGlitchBreakBox::ResetBreak()
{
    StopTicker();
    if (bBroken) SetRenderScale(FVector2D(1.0, 1.0));
    if (bHidden) SetRenderOpacity(SavedRenderOpacity);
    if (bBroken) SetRetainRendering(false);
    bBroken = false;
    bHidden = false;
    BreakElapsed = 0.0f;
}

void UTerGlitchBreakBox::SetBreakTime(float Seconds) const
{
    if (UMaterialInstanceDynamic* Material = GetEffectMaterial())
    {
        Material->SetScalarParameterValue(TerGlitchBreak::BreakTime, Seconds);
    }
}

void UTerGlitchBreakBox::StopTicker()
{
    if (TickerHandle.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
        TickerHandle.Reset();
    }
}

void UTerGlitchBreakBox::ReleaseSlateResources(bool bReleaseChildren)
{
    ResetBreak();
    Super::ReleaseSlateResources(bReleaseChildren);
}

UTerGlitchBreakBox* UTerGlitchBreakBox::FindGlitchBreakBox(const UWidget* Widget)
{
    for (UWidget* Parent = Widget ? Widget->GetParent() : nullptr; Parent; Parent = Parent->GetParent())
    {
        if (UTerGlitchBreakBox* Box = Cast<UTerGlitchBreakBox>(Parent)) return Box;
    }
    return nullptr;
}

void UTerGlitchBreakBox::SetProgressBarPercent(UProgressBar* Bar, float Percent, bool bAllowBreak)
{
    if (!Bar) return;
    UTerGlitchBreakBox* Box = FindGlitchBreakBox(Bar);
    if (Box && Box->IsBroken())
    {
        // 깨진 동안 0이 유지되면 고정한 마지막 모습을 그대로 둔다.
        if (bAllowBreak && Percent <= 0.0f) return;
        Box->ResetBreak();
    }
    else if (Box && bAllowBreak && Percent <= 0.0f && Bar->GetPercent() > 0.0f)
    {
        // 바를 줄이기 전에 현재 모습을 찍어야 하므로 비율은 그대로 둔다.
        Box->PlayBreak();
        return;
    }
    if (Bar->GetPercent() != Percent) Bar->SetPercent(Percent);
}

#if WITH_EDITOR
const FText UTerGlitchBreakBox::GetPaletteCategory()
{
    return LOCTEXT("PaletteCategory", "Ter");
}
#endif

#undef LOCTEXT_NAMESPACE
