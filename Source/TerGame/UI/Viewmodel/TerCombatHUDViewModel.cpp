#include "UI/Viewmodel/TerCombatHUDViewModel.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerAttackMessage.h"
#include "Player/TerPlayerTags.h"
#include "TimerManager.h"

bool UTerCombatHUDViewModel::StartListening(APlayerController* PlayerController, float HideDelay)
{
    StopListening();
    if (!IsValid(PlayerController) || !UGameplayMessageSubsystem::HasInstance(PlayerController))
    {
        return false;
    }
    OwnerController = PlayerController;
    TimerWorld = PlayerController->GetWorld();
    HideDelaySeconds = FMath::IsFinite(HideDelay) ? FMath::Max(0.01f, HideDelay) : 5.0f;
    AttackListener = UGameplayMessageSubsystem::Get(PlayerController).RegisterListener(
        TerPlayerTags::Message_Player_AttackStarted, this, &ThisClass::HandleAttackStarted);
    return true;
}

void UTerCombatHUDViewModel::StopListening()
{
    AttackListener.Unregister();
    if (UWorld* World = TimerWorld.Get())
    {
        World->GetTimerManager().ClearTimer(HideTimer);
    }
    TimerWorld.Reset();
    OwnerController.Reset();
    FTSTicker::GetCoreTicker().RemoveTicker(FadeHandle);
    FadeHandle.Reset();
    TargetOpacity = 0.0f;
    UE_MVVM_SET_PROPERTY_VALUE(HUDOpacity, 0.0f);
}

void UTerCombatHUDViewModel::HandleAttackStarted(
    FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message)
{
    const APlayerController* Controller = OwnerController.Get();
    UWorld* World = TimerWorld.Get();
    if (!Controller || !World || !Message.Character || Controller->GetPawn() != Message.Character)
    {
        return;
    }
    SetHUDVisible(true);
    // 같은 핸들을 갱신하므로 연속 공격마다 마지막 공격 기준으로 대기 시간이 다시 시작된다.
    World->GetTimerManager().SetTimer(HideTimer, this, &ThisClass::HideHUD, HideDelaySeconds, false);
}

void UTerCombatHUDViewModel::HideHUD()
{
    SetHUDVisible(false);
}

void UTerCombatHUDViewModel::SetHUDVisible(bool bVisible)
{
    TargetOpacity = bVisible ? 1.0f : 0.0f;
    if (!FadeHandle.IsValid() && HUDOpacity != TargetOpacity)
    {
        FadeHandle = FTSTicker::GetCoreTicker().AddTicker(
            FTickerDelegate::CreateUObject(this, &ThisClass::TickHUDOpacity));
    }
}

bool UTerCombatHUDViewModel::TickHUDOpacity(float DeltaTime)
{
    // 전환 중에만 갱신한다. 반대 요청이 오면 현재 불투명도에서 방향을 바꾼다.
    UE_MVVM_SET_PROPERTY_VALUE(HUDOpacity,
        FMath::FInterpConstantTo(HUDOpacity, TargetOpacity, DeltaTime, 1.0f / FadeDuration));
    if (HUDOpacity == TargetOpacity)
    {
        FadeHandle.Reset();
        return false;
    }
    return true;
}

void UTerCombatHUDViewModel::BeginDestroy()
{
    StopListening();
    Super::BeginDestroy();
}
