#include "UI/Viewmodel/TerPlayerCombatViewModel.h"

#include "Engine/Engine.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerUIMessages.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"

bool UTerPlayerCombatViewModel::StartListening(UObject* WorldContextObject)
{
    UWorld* World = GEngine && IsValid(WorldContextObject)
        ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
    if (!World || !UGameplayMessageSubsystem::HasInstance(World))
    {
        StopListening();
        return false;
    }

    UGameplayMessageSubsystem& Router = UGameplayMessageSubsystem::Get(World);
    if (MessageSubsystem.Get() == &Router && Listeners.Num() == 5)
    {
        return true;
    }

    StopListening();
    MessageSubsystem = &Router;
    AnimationWorld = World;
    Listeners.Add(Router.RegisterListener(TerPlayerTags::UI_AttackStack_Changed,
        this, &ThisClass::HandleAttackStackChanged));
    Listeners.Add(Router.RegisterListener(TerPlayerTags::UI_AttackStack_Reset,
        this, &ThisClass::HandleAttackStackReset));
    Listeners.Add(Router.RegisterListener(TerPlayerTags::UI_Burst_ChargeStarted,
        this, &ThisClass::HandleBurstStarted));
    Listeners.Add(Router.RegisterListener(TerPlayerTags::UI_Burst_ProgressChanged,
        this, &ThisClass::HandleBurstProgress));
    Listeners.Add(Router.RegisterListener(TerPlayerTags::UI_Burst_ChargeEnded,
        this, &ThisClass::HandleBurstEnded));
    return true;
}

void UTerPlayerCombatViewModel::StopListening()
{
    for (FGameplayMessageListenerHandle& Listener : Listeners)
    {
        Listener.Unregister();
    }
    Listeners.Reset();
    MessageSubsystem.Reset();
    AnimationWorld.Reset();
    ResetState();
}

void UTerPlayerCombatViewModel::ResetState()
{
    FTSTicker::RemoveTicker(BurstFadeHandle);
    BurstFadeHandle.Reset();
    SetAttackInputs({});
    UE_MVVM_SET_PROPERTY_VALUE(bIsBurstCharging, false);
    UE_MVVM_SET_PROPERTY_VALUE(BurstOpacity, 0.0f);
    UE_MVVM_SET_PROPERTY_VALUE(BurstChargeProgress, 0.0f);
    UE_MVVM_SET_PROPERTY_VALUE(bBurstExecuted, false);
}

void UTerPlayerCombatViewModel::HandleAttackStackChanged(FGameplayTag Channel,
    const FTerPlayerUIAttackStackMessage& Message)
{
    SetAttackInputs(Message.Inputs);
}

void UTerPlayerCombatViewModel::HandleAttackStackReset(FGameplayTag Channel,
    const FTerPlayerUIEmptyMessage& Message)
{
    SetAttackInputs({});
}

void UTerPlayerCombatViewModel::HandleBurstStarted(FGameplayTag Channel,
    const FTerPlayerUIEmptyMessage& Message)
{
    UE_MVVM_SET_PROPERTY_VALUE(bBurstExecuted, false);
    UE_MVVM_SET_PROPERTY_VALUE(BurstChargeProgress, 0.0f);
    SetBurstCharging(true);
}

void UTerPlayerCombatViewModel::HandleBurstProgress(FGameplayTag Channel,
    const FTerPlayerUIBurstProgressMessage& Message)
{
    // 종료 후 도착한 진행률로 UI를 다시 켜지 않는다. 시작/종료가 차지 상태를 결정한다.
    if (bIsBurstCharging)
    {
        const float Progress = FMath::IsFinite(Message.Progress)
            ? FMath::Clamp(Message.Progress, 0.0f, 1.0f) : 0.0f;
        UE_MVVM_SET_PROPERTY_VALUE(BurstChargeProgress, Progress);
    }
}

void UTerPlayerCombatViewModel::HandleBurstEnded(FGameplayTag Channel,
    const FTerPlayerUIBurstEndedMessage& Message)
{
    UE_MVVM_SET_PROPERTY_VALUE(bBurstExecuted, Message.bBurstExecuted);
    UE_MVVM_SET_PROPERTY_VALUE(BurstChargeProgress, 0.0f);
    SetBurstCharging(false);
}

void UTerPlayerCombatViewModel::SetAttackInputs(const TArray<ETerAttackInput>& Inputs)
{
    TArray<FLinearColor> Colors;
    FLinearColor Sum = FLinearColor::Transparent;
    for (const ETerAttackInput Input : Inputs)
    {
        Sum += Colors.Add_GetRef(GetAttackInputColor(Input));
    }

    // 색을 먼저 갱신해 AttackInputs 변경 알림 시점에 색 배열이 이미 맞도록 한다.
    UE_MVVM_SET_PROPERTY_VALUE(AttackInputColors, Colors);
    UE_MVVM_SET_PROPERTY_VALUE(AttackInputBlendColor,
        Inputs.IsEmpty() ? FLinearColor::Transparent : Sum / Inputs.Num());
    UE_MVVM_SET_PROPERTY_VALUE(AttackInputs, Inputs);
    UE_MVVM_SET_PROPERTY_VALUE(AttackInputCount, Inputs.Num());
}

void UTerPlayerCombatViewModel::SetBurstCharging(bool bCharging)
{
    UE_MVVM_SET_PROPERTY_VALUE(bIsBurstCharging, bCharging);
    if (!BurstFadeHandle.IsValid() && BurstOpacity != (bCharging ? 1.0f : 0.0f))
    {
        BurstFadeHandle = FTSTicker::GetCoreTicker().AddTicker(
            FTickerDelegate::CreateUObject(this, &ThisClass::TickBurstOpacity));
    }
}

bool UTerPlayerCombatViewModel::TickBurstOpacity(float DeltaTime)
{
    DeltaTime = UTerHUDAnimationLibrary::GetHUDDeltaSeconds(AnimationWorld.Get());
    const float Target = bIsBurstCharging ? 1.0f : 0.0f;
    UE_MVVM_SET_PROPERTY_VALUE(BurstOpacity,
        FMath::FInterpConstantTo(BurstOpacity, Target, DeltaTime, 1.0f / BurstFadeDuration));
    if (BurstOpacity == Target)
    {
        BurstFadeHandle.Reset();
        return false;
    }
    return true;
}

void UTerPlayerCombatViewModel::BeginDestroy()
{
    StopListening();
    Super::BeginDestroy();
}

FLinearColor UTerPlayerCombatViewModel::GetAttackInputColor(ETerAttackInput Input)
{
    // 디자인 hex는 sRGB이므로 FColor 경유로 선형 색으로 변환한다.
    return Input == ETerAttackInput::Strong
        ? FLinearColor(FColor(0x7B, 0x1A, 0x20)) : FLinearColor(FColor(0x1C, 0x5C, 0x7C));
}
