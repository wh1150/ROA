#include "UI/Foundation/TerHUDNoiseRootLayout.h"

#include "Components/RetainerBox.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/TerPlayerTags.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

UTerHUDNoiseRootLayout::UTerHUDNoiseRootLayout(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    UnshieldedHitNoise.Strength = 0.35f;
    UnshieldedHitNoise.Duration = 0.4f;
    ShieldBreakNoise.Strength = 0.55f;
    ShieldBreakNoise.Duration = 0.65f;
    DeathNoise.Strength = 1.0f;
    DeathNoise.Duration = 1.5f;
}

void UTerHUDNoiseRootLayout::NativeConstruct()
{
    Super::NativeConstruct();
    StopNoise();
    if (HUDNoiseRetainer && HUDNoiseRetainer->IsVisible())
    {
        ShownDeathHUDVisibility = HUDNoiseRetainer->GetVisibility();
    }
    ResetDeathPresentation();
    NoiseListener.Unregister();
    if (UGameplayMessageSubsystem::HasInstance(this))
    {
        NoiseListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
            TerPlayerTags::UI_HUD_Noise, this, &ThisClass::HandleNoise);
    }
}

void UTerHUDNoiseRootLayout::NativeDestruct()
{
    NoiseListener.Unregister();
    StopNoise();
    NoiseMID = nullptr;
    Super::NativeDestruct();
}

void UTerHUDNoiseRootLayout::RequestNoise(const ETerHUDNoiseEvent Event)
{
    if (!GetOwningPlayerPawn() || !UGameplayMessageSubsystem::HasInstance(this))
    {
        return;
    }
    FTerHUDNoiseMessage Message;
    Message.Avatar = GetOwningPlayerPawn();
    Message.Event = Event;
    UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_HUD_Noise, Message);
}

void UTerHUDNoiseRootLayout::HandleNoise(FGameplayTag Channel, const FTerHUDNoiseMessage& Message)
{
    if (!GetOwningPlayer() || Message.Avatar != GetOwningPlayerPawn() || !Message.Avatar)
    {
        return;
    }
    if (PresentationPawn.Get() != GetOwningPlayerPawn()) ResetDeathPresentation();
    if (bDeathStarted) return;
    if (Message.Event == ETerHUDNoiseEvent::Death)
    {
        bDeathStarted = true;
        UpdateDeathBlink(0.0f);
    }
    // 사망 종료 연출은 노이즈 MI 유무와 독립적으로 실행한다.
    if (bDeathComplete || !HUDNoiseRetainer || !NoiseMaterial) return;
    const FTerHUDNoiseProfile& Profile = Message.Event == ETerHUDNoiseEvent::Death ? DeathNoise
        : Message.Event == ETerHUDNoiseEvent::ShieldBreak ? ShieldBreakNoise
        : Message.Event == ETerHUDNoiseEvent::UnshieldedHit ? UnshieldedHitNoise : HitNoise;
    const float Strength = FMath::Clamp(Profile.Strength, 0.0f, 1.0f);
    if (!FMath::IsFinite(Strength) || !FMath::IsFinite(Profile.Duration)
        || Strength <= 0.0f || Profile.Duration <= 0.0f || ActiveStrength > Strength)
    {
        return;
    }
    if (!NoiseMID || HUDNoiseRetainer->GetEffectMaterialInterface() != NoiseMaterial)
    {
        HUDNoiseRetainer->SetTextureParameter(TEXT("Texture"));
        HUDNoiseRetainer->SetEffectMaterial(NoiseMaterial);
        NoiseMID = HUDNoiseRetainer->GetEffectMaterial();
    }
    if (!NoiseMID)
    {
        return;
    }
    ActiveStrength = Strength;
    ActiveDuration = FMath::Max(0.01f, Profile.Duration);
    Elapsed = 0.0f;
    NoiseMID->SetScalarParameterValue(TEXT("NoiseStrength"), ActiveStrength);
    NoiseMID->SetScalarParameterValue(TEXT("NoiseDuration"), ActiveDuration);
    NoiseMID->SetScalarParameterValue(TEXT("NoiseAge"), 0.0f);
    HUDNoiseRetainer->SetRetainRendering(true);
    HUDNoiseRetainer->RequestRender();
}

void UTerHUDNoiseRootLayout::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (PresentationPawn.Get() != GetOwningPlayerPawn())
    {
        StopNoise();
        ResetDeathPresentation();
    }
    const float Delta = GetWorld() && !GetWorld()->IsPaused()
        ? FMath::Max(0.0f, GetWorld()->GetDeltaSeconds()) : 0.0f;
    if (Delta > 0.0f) UpdateDeathBlink(Delta);
    if (ActiveStrength <= 0.0f || !NoiseMID || !GetWorld() || GetWorld()->IsPaused())
    {
        return;
    }
    if (Delta <= 0.0f)
    {
        return;
    }
    Elapsed += Delta;
    if (Elapsed >= ActiveDuration)
    {
        StopNoise();
        return;
    }
    // 한 개의 시간 값만 연출 중 전송한다. 일시정지·시간 배율을 HUD와 일치시킨다.
    NoiseMID->SetScalarParameterValue(TEXT("NoiseAge"), Elapsed);
    HUDNoiseRetainer->RequestRender();
}

void UTerHUDNoiseRootLayout::ResetDeathPresentation()
{
    PresentationPawn = GetOwningPlayerPawn();
    DeathElapsed = 0.0f;
    bDeathStarted = false;
    bDeathComplete = false;
    if (HUDNoiseRetainer)
    {
        HUDNoiseRetainer->SetRenderOpacity(1.0f);
        HUDNoiseRetainer->SetVisibility(ShownDeathHUDVisibility);
    }
}

void UTerHUDNoiseRootLayout::UpdateDeathBlink(const float DeltaTime)
{
    if (!bDeathStarted || bDeathComplete || !HUDNoiseRetainer) return;
    DeathElapsed += DeltaTime;
    if (DeathBlinkDuration <= 0.0f || DeathElapsed >= DeathBlinkDuration)
    {
        HUDNoiseRetainer->SetRenderOpacity(0.0f);
        HUDNoiseRetainer->SetVisibility(ESlateVisibility::Collapsed);
        bDeathComplete = true;
        StopNoise();
        return;
    }
    // BP에 구성된 HUD 그룹을 한 번에 점멸시켜 타겟·아머와 일반 HUD의 종료를 맞춘다.
    const float Opacity = UTerUIEffectLibrary::GetToggleBlink(
        DeathElapsed / DeathBlinkDuration, DeathBlinkCount);
    if (HUDNoiseRetainer->GetRenderOpacity() != Opacity)
    {
        HUDNoiseRetainer->SetRenderOpacity(Opacity);
    }
}

void UTerHUDNoiseRootLayout::StopNoise()
{
    ActiveStrength = 0.0f;
    ActiveDuration = 0.0f;
    Elapsed = 0.0f;
    if (HUDNoiseRetainer)
    {
        HUDNoiseRetainer->SetRetainRendering(false);
    }
}

