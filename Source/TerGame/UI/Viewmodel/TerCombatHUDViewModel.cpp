#include "UI/Viewmodel/TerCombatHUDViewModel.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerAttackMessage.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerUIMessages.h"
#include "TimerManager.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"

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
    UGameplayMessageSubsystem& Router = UGameplayMessageSubsystem::Get(PlayerController);
    AttackListener = Router.RegisterListener(
        TerPlayerTags::Message_Player_AttackStarted, this, &ThisClass::HandleAttackStarted);
    HealthListener = Router.RegisterListener(
        TerPlayerTags::UI_Health_Changed, this, &ThisClass::HandleHealthChanged);
    // 현재 HP를 먼저 받아 기준값만 저장한다. HUD 생성 자체는 표시 트리거가 아니다.
    FTerPlayerUIHealthRequest Request;
    Request.PlayerController = PlayerController;
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Request, Request);
    return true;
}

void UTerCombatHUDViewModel::StopListening()
{
    AttackListener.Unregister();
    HealthListener.Unregister();
    HealthSource.Reset();
    LastHP = 0.0f;
    bHasHealthSnapshot = false;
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
    if (!Controller || !Message.Character || Controller->GetPawn() != Message.Character)
    {
        return;
    }
    ShowHUDAndResetTimer();
}

void UTerCombatHUDViewModel::HandleHealthChanged(
    FGameplayTag Channel, const FTerPlayerUIHealthMessage& Message)
{
    const APlayerController* Controller = OwnerController.Get();
    if (!Controller || !Message.PlayerState || Controller->PlayerState != Message.PlayerState
        || !FMath::IsFinite(Message.HP))
    {
        return;
    }
    const bool bHPChanged = bHasHealthSnapshot && HealthSource == Message.PlayerState
        && LastHP != Message.HP;
    HealthSource = Message.PlayerState;
    LastHP = Message.HP;
    bHasHealthSnapshot = true;
    // 초기 스냅샷과 MaxHP만 바뀐 메시지는 표시 트리거에서 제외한다.
    if (bHPChanged)
    {
        ShowHUDAndResetTimer();
    }
}

void UTerCombatHUDViewModel::ShowHUDAndResetTimer()
{
    if (UWorld* World = TimerWorld.Get())
    {
        SetHUDVisible(true);
        // 공격·피해·회복은 같은 타이머를 갱신하고 마지막 이벤트부터 대기한다.
        World->GetTimerManager().SetTimer(HideTimer, this, &ThisClass::HideHUD, HideDelaySeconds, false);
    }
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
    DeltaTime = UTerHUDAnimationLibrary::GetHUDDeltaSeconds(TimerWorld.Get());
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
