#include "UI/Foundation/TerHUDNoiseSurfaceWidget.h"

#include "Components/RetainerBox.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/TerPlayerTags.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

UTerHUDNoiseSurfaceWidget::UTerHUDNoiseSurfaceWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    UnshieldedHitNoise.Strength = 0.35f;
    UnshieldedHitNoise.Duration = 0.4f;
    ShieldBreakNoise.Strength = 0.55f;
    ShieldBreakNoise.Duration = 0.65f;
    DeathNoise.Strength = 1.0f;
    DeathNoise.EndStrength = 2.0f;
    DeathNoise.Duration = 1.5f;
}

void UTerHUDNoiseSurfaceWidget::NativeConstruct()
{
    Super::NativeConstruct();
    StopNoise();
    if (HUDRetainer && HUDRetainer->IsVisible())
    {
        ShownDeathHUDVisibility = HUDRetainer->GetVisibility();
    }
    ResetDeathPresentation();
    NoiseListener.Unregister();
    if (UGameplayMessageSubsystem::HasInstance(this))
    {
        NoiseListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
            TerPlayerTags::UI_HUD_Noise, this, &ThisClass::HandleNoise);
    }
}

void UTerHUDNoiseSurfaceWidget::NativeDestruct()
{
    NoiseListener.Unregister();
    StopNoise();
    NoiseMID = nullptr;
    Super::NativeDestruct();
}

void UTerHUDNoiseSurfaceWidget::RequestNoise(const ETerHUDNoiseEvent Event)
{
    APawn* Pawn = GetOwningPlayerPawn();
    if (!Pawn || !UGameplayMessageSubsystem::HasInstance(this))
    {
        return;
    }
    FTerHUDNoiseMessage Message;
    Message.Avatar = Pawn;
    Message.Event = Event;
    UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_HUD_Noise, Message);
}

void UTerHUDNoiseSurfaceWidget::HandleNoise(FGameplayTag, const FTerHUDNoiseMessage& Message)
{
    APawn* Pawn = GetOwningPlayerPawn();
    if (!Pawn || Message.Avatar != Pawn)
    {
        return;
    }
    if (PresentationPawn.Get() != Pawn)
    {
        StopNoise();
        ResetDeathPresentation();
    }
    if (bDeathStarted)
    {
        return;
    }
    if (Message.Event == ETerHUDNoiseEvent::Death)
    {
        StopNoise();
        bDeathStarted = true;
        UpdateDeathBlink(0.0f);
    }
    StartNoise(GetNoiseProfile(Message.Event));
}

const FTerHUDNoiseProfile& UTerHUDNoiseSurfaceWidget::GetNoiseProfile(const ETerHUDNoiseEvent Event) const
{
    switch (Event)
    {
    case ETerHUDNoiseEvent::Death:
        return DeathNoise;
    case ETerHUDNoiseEvent::ShieldBreak:
        return ShieldBreakNoise;
    case ETerHUDNoiseEvent::UnshieldedHit:
        return UnshieldedHitNoise;
    default:
        return HitNoise;
    }
}

void UTerHUDNoiseSurfaceWidget::StartNoise(const FTerHUDNoiseProfile& Profile)
{
    // 사망 종료 연출은 노이즈 MI 유무와 독립적으로 실행한다.
    if (bDeathComplete || !bEffectEnabled || !HUDRetainer || !EffectMaterial)
    {
        return;
    }
    const float Strength = FMath::Max(Profile.Strength, 0.0f);
    const float EndStrength = FMath::Max(Profile.EndStrength, 0.0f);
    const float PeakStrength = FMath::Max(Strength, EndStrength);
    const float PreviousPeak = FMath::Max(ActiveProfile.Strength, ActiveProfile.EndStrength);
    if (!FMath::IsFinite(Strength) || !FMath::IsFinite(EndStrength) || !FMath::IsFinite(Profile.Duration)
        || PeakStrength <= 0.0f || Profile.Duration <= 0.0f
        || (ActiveDuration > 0.0f && PreviousPeak > PeakStrength))
    {
        return;
    }
    if (HUDRetainer->GetTextureParameter() != TEXT("Texture"))
    {
        HUDRetainer->SetTextureParameter(TEXT("Texture"));
    }
    if (HUDRetainer->GetEffectMaterialInterface() != EffectMaterial)
    {
        HUDRetainer->SetEffectMaterial(EffectMaterial);
    }
    // Retainer의 Slate 재생성으로 MID가 바뀌어도 다음 이벤트는 현재 인스턴스를 사용한다.
    NoiseMID = HUDRetainer->GetEffectMaterial();
    if (!NoiseMID)
    {
        return;
    }
    ActiveProfile = Profile;
    ActiveProfile.Strength = Strength;
    ActiveProfile.EndStrength = EndStrength;
    ActiveDuration = FMath::Max(0.01f, Profile.Duration);
    Elapsed = 0.0f;
    ActiveStrength = GetNoiseStrength();
    NoiseMID->SetScalarParameterValue(TEXT("NoiseStrength"), ActiveStrength);
    NoiseMID->SetScalarParameterValue(TEXT("NoiseAge"), 0.0f);
    HUDRetainer->SetRetainRendering(true);
    HUDRetainer->RequestRender();
}

void UTerHUDNoiseSurfaceWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (PresentationPawn.Get() != GetOwningPlayerPawn())
    {
        StopNoise();
        ResetDeathPresentation();
    }
    if (ActiveDuration <= 0.0f && (!bDeathStarted || bDeathComplete))
    {
        return;
    }
    const UWorld* World = GetWorld();
    if (!World || World->IsPaused())
    {
        return;
    }
    const float DeltaTime = FMath::Max(0.0f, World->GetDeltaSeconds());
    if (DeltaTime <= 0.0f)
    {
        return;
    }
    UpdateDeathBlink(DeltaTime);
    UpdateNoise(DeltaTime);
}

void UTerHUDNoiseSurfaceWidget::UpdateNoise(const float DeltaTime)
{
    if (!bEffectEnabled)
    {
        StopNoise();
        return;
    }
    if (ActiveDuration <= 0.0f || !NoiseMID)
    {
        return;
    }
    Elapsed += FMath::Max(0.0f, DeltaTime);
    if (Elapsed >= ActiveDuration)
    {
        StopNoise();
        return;
    }
    // 패턴 시간과 변경된 강도만 보낸다. 모든 이벤트가 동일한 프로필 보간을 사용한다.
    static const FName NoiseAgeName(TEXT("NoiseAge"));
    NoiseMID->SetScalarParameterValue(NoiseAgeName, Elapsed);
    const float Strength = GetNoiseStrength();
    if (ActiveStrength != Strength)
    {
        static const FName StrengthName(TEXT("NoiseStrength"));
        NoiseMID->SetScalarParameterValue(StrengthName, Strength);
        ActiveStrength = Strength;
    }
    HUDRetainer->RequestRender();
}

float UTerHUDNoiseSurfaceWidget::GetNoiseStrength() const
{
    const float Time = ActiveDuration > 0.0f ? Elapsed / ActiveDuration : 1.0f;
    const float Progress = UTerUIEffectLibrary::EvaluateProgress(ActiveProfile.Curve, Time);
    return FMath::Lerp(ActiveProfile.Strength, ActiveProfile.EndStrength, Progress);
}

void UTerHUDNoiseSurfaceWidget::ResetDeathPresentation()
{
    PresentationPawn = GetOwningPlayerPawn();
    DeathElapsed = 0.0f;
    bDeathStarted = false;
    bDeathComplete = false;
    if (HUDRetainer)
    {
        HUDRetainer->SetRenderOpacity(1.0f);
        HUDRetainer->SetVisibility(ShownDeathHUDVisibility);
    }
}

void UTerHUDNoiseSurfaceWidget::UpdateDeathBlink(const float DeltaTime)
{
    if (!bDeathStarted || bDeathComplete || !HUDRetainer)
    {
        return;
    }
    DeathElapsed += FMath::Max(0.0f, DeltaTime);
    const float BlinkElapsed = DeathElapsed - FMath::Max(0.0f, DeathBlinkDelay);
    if (BlinkElapsed < 0.0f) return;
    if (DeathBlinkDuration <= 0.0f || BlinkElapsed >= DeathBlinkDuration)
    {
        HUDRetainer->SetRenderOpacity(0.0f);
        HUDRetainer->SetVisibility(ESlateVisibility::Collapsed);
        bDeathComplete = true;
        StopNoise();
        return;
    }
    // BP에 구성된 HUD 그룹을 한 번에 점멸시켜 타겟·아머와 일반 HUD의 종료를 맞춘다.
    const float Opacity = UTerUIEffectLibrary::GetToggleBlink(
        BlinkElapsed / DeathBlinkDuration, DeathBlinkCount);
    if (HUDRetainer->GetRenderOpacity() != Opacity)
    {
        HUDRetainer->SetRenderOpacity(Opacity);
    }
}

void UTerHUDNoiseSurfaceWidget::StopNoise()
{
    ActiveProfile = FTerHUDNoiseProfile();
    ActiveStrength = 0.0f;
    ActiveDuration = 0.0f;
    Elapsed = 0.0f;
    if (HUDRetainer)
    {
        HUDRetainer->SetRetainRendering(false);
    }
}

