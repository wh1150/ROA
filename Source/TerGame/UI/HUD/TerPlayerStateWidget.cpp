#include "UI/HUD/TerPlayerStateWidget.h"

#include "Components/Image.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

UTerPlayerStateWidget::UTerPlayerStateWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    bUseWorldTime = true;
    DashDim.Current = DashDim.Target = DashDim.Start = 1.0f;
}

void UTerPlayerStateWidget::FScalarBlend::SetTarget(float Value)
{
    Value = FMath::Clamp(Value, 0.0f, 1.0f);
    if (FMath::IsNearlyEqual(Target, Value)) return;
    Start = Current;
    Target = Value;
    Elapsed = 0.0f;
}

bool UTerPlayerStateWidget::FScalarBlend::Update(float DeltaTime, float Duration, const UCurveFloat* Curve)
{
    if (Current == Target) return false;
    Elapsed += FMath::Max(0.0f, DeltaTime);
    const float Time = Duration > 0.0f ? FMath::Min(Elapsed / Duration, 1.0f) : 1.0f;
    const float Previous = Current;
    const float Progress = UTerUIEffectLibrary::EvaluateProgress(Curve, Time);
    Current = Time >= 1.0f ? Target : FMath::Lerp(Start, Target, Progress);
    return Previous != Current;
}

void UTerPlayerStateWidget::NativeConstruct()
{
    HealWidget = GetWidgetFromName(HealPulseWidgetName);
    HealPawn = GetOwningPlayerPawn();
    if (HealWidget.IsValid()) HealBaseScale = HealWidget->GetRenderTransform().Scale;
    HealListener.Unregister();
    if (UGameplayMessageSubsystem::HasInstance(this))
    {
        HealListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
            TerPlayerTags::UI_Health_Changed, this, &ThisClass::HandleHeal);
    }
    // BP Construct가 메시지 구독을 시작하기 전에 초기 MID를 연결한다. 초기 MVVM 값도 보존한다.
    RefreshGaugeMaterials();
    Super::NativeConstruct();
}

void UTerPlayerStateWidget::NativeDestruct()
{
    HealListener.Unregister();
    if (HealWidget.IsValid()) HealWidget->SetRenderScale(HealBaseScale);
    HealWidget.Reset();
    HealSource.Reset();
    bHasHealHP = false;
    HealPulse = FTerHUDMotionPulse();
    ShieldMaterial = nullptr;
    DashMaterial = nullptr;
    Super::NativeDestruct();
}

void UTerPlayerStateWidget::RefreshGaugeMaterials()
{
    ShieldMaterial = Image_shield ? Image_shield->GetDynamicMaterial() : nullptr;
    DashMaterial = Image_dash ? Image_dash->GetDynamicMaterial() : nullptr;
    SetMaterialScalar(ShieldMaterial, TEXT("Percent"), ShieldFill.Current);
    SetMaterialScalar(DashMaterial, TEXT("Percent"), DashFill.Current);
    SetShieldGaugeMaximum(ShieldMaximum);
    SetDashGaugeMaximum(DashMaximum);
    ApplyDashColor();
}

void UTerPlayerStateWidget::SetShieldGaugePercent(float Value)
{
    ShieldFill.SetTarget(Value);
}

void UTerPlayerStateWidget::SetDashGaugePercent(float Value)
{
    DashFill.SetTarget(Value);
}

void UTerPlayerStateWidget::SetShieldGaugeMaximum(float Value)
{
    ShieldMaximum = FMath::Max(0.0f, Value);
    SetMaterialScalar(ShieldMaterial, TEXT("SegmentCount"),
        FMath::FloorToFloat(ShieldMaximum / FMath::Max(0.01f, ShieldUnitsPerSegment)));
}

void UTerPlayerStateWidget::SetDashGaugeMaximum(int32 Value)
{
    DashMaximum = FMath::Max(0, Value);
    SetMaterialScalar(DashMaterial, TEXT("SegmentCount"), float(DashMaximum));
}

void UTerPlayerStateWidget::SetDashAvailability(bool bAvailable)
{
    DashDim.SetTarget(bAvailable ? 0.0f : 1.0f);
}

void UTerPlayerStateWidget::ApplyDashColor() const
{
    SetMaterialScalar(DashMaterial, TEXT("Desaturation"), DashDim.Current * DashUnavailableDesaturation);
    SetMaterialScalar(DashMaterial, TEXT("Brightness"),
        FMath::Lerp(1.0f, DashUnavailableBrightnessScale, DashDim.Current));
}

void UTerPlayerStateWidget::SetMaterialScalar(UMaterialInstanceDynamic* Material, FName Name, float Value)
{
    if (Material) Material->SetScalarParameterValue(Name, Value);
}

void UTerPlayerStateWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    const float Seconds = UTerHUDAnimationLibrary::GetHUDDeltaSeconds(this);
    if (Seconds <= 0.0f) return;
    if (ShieldFill.Update(Seconds, ShieldGaugeBlendDuration))
    {
        SetMaterialScalar(ShieldMaterial, TEXT("Percent"), ShieldFill.Current);
    }
    if (DashFill.Update(Seconds, DashGaugeBlendDuration))
    {
        SetMaterialScalar(DashMaterial, TEXT("Percent"), DashFill.Current);
    }
    if (DashDim.Update(Seconds, DashAvailabilityBlendDuration, DashAvailabilityBlendCurve)) ApplyDashColor();
    if (HealPawn.Get() != GetOwningPlayerPawn())
    {
        HealPawn = GetOwningPlayerPawn();
        HealPulse = FTerHUDMotionPulse();
        bHasHealHP = false;
        if (HealWidget.IsValid()) HealWidget->SetRenderScale(HealBaseScale);
        if (UGameplayMessageSubsystem::HasInstance(this))
        {
            FTerPlayerUIHealthRequest Request;
            Request.PlayerController = GetOwningPlayer();
            UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_Health_Request, Request);
        }
    }
    if (HealPulse.bActive && HealWidget.IsValid())
    {
        HealPulse.Update(Seconds, HealPulseTiming);
        HealWidget->SetRenderScale(HealBaseScale * FMath::Lerp(1.0f, HealPulseScale, HealPulse.Value));
    }
}

void UTerPlayerStateWidget::HandleHeal(FGameplayTag, const FTerPlayerUIHealthMessage& Message)
{
    if (!GetOwningPlayer() || Message.PlayerState != GetOwningPlayer()->PlayerState
        || !Message.PlayerState || !FMath::IsFinite(Message.HP)) return;
    if (bHasHealHP && HealSource == Message.PlayerState && Message.HP > LastHealHP)
    {
        HealPulse.Play();
    }
    else if (Message.HP <= 0.0f)
    {
        HealPulse = FTerHUDMotionPulse();
        if (HealWidget.IsValid()) HealWidget->SetRenderScale(HealBaseScale);
    }
    HealSource = Message.PlayerState;
    LastHealHP = Message.HP;
    bHasHealHP = true;
}
