#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"
#include "Player/TerPlayerAttackMessage.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerUIMessages.h"
#include "TimerManager.h"
#include "UI/Viewmodel/TerCombatHUDViewModel.h"
#include "UI/TargetInfo/TerTargetInfoMessages.h"
#include "UI/TargetInfo/TerTargetInfoTags.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerCombatHUDViewModelTest,
    "Ter.UI.CombatHUD.OwnerAndLastAttackTimer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerCombatHUDViewModelTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
    Instance->InitializeStandalone();
    UWorld* World = Instance->GetWorld();
    APlayerController* Controller = World->SpawnActor<APlayerController>();
    ATerPlayerState* State = World->SpawnActor<ATerPlayerState>();
    ATerPlayerState* OtherState = World->SpawnActor<ATerPlayerState>();
    Controller->SetPlayerState(State);
    APawn* Pawn = World->SpawnActor<APawn>();
    APawn* OtherPawn = World->SpawnActor<APawn>();
    Controller->Possess(Pawn);
    TStrongObjectPtr<UTerCombatHUDViewModel> Model(NewObject<UTerCombatHUDViewModel>());
    TestFalse(TEXT("Null owner rejected"), Model->StartListening(nullptr));
    TestTrue(TEXT("Owner subscribes"), Model->StartListening(Controller));
    TestFalse(TEXT("HUD starts hidden"), Model->HUDOpacity == 1.0f);
    UGameplayMessageSubsystem& Router = UGameplayMessageSubsystem::Get(Controller);
    // 페이드 시간은 테스트가 직접 진행하여 프레임 속도와 무관하게 중간 값을 확인한다.
    const auto AdvanceFade = [&Model, World](float Seconds)
    {
        World->DeltaTimeSeconds = Seconds;
        FTSTicker::GetCoreTicker().RemoveTicker(Model->FadeHandle);
        Model->FadeHandle.Reset();
        Model->TickHUDOpacity(Seconds);
    };
    const auto AdvanceTime = [World](float Seconds)
    {
        ++GFrameCounter;
        World->GetTimerManager().Tick(Seconds);
    };
    FTerPlayerUIHealthMessage Health;
    Health.PlayerState = State;
    Health.HP = 100.0f;
    Health.MaxHP = 100.0f;
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Changed, Health);
    TestEqual(TEXT("Initial HP snapshot does not reveal HUD"), Model->TargetOpacity, 0.0f);
    Health.MaxHP = 200.0f;
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Changed, Health);
    TestEqual(TEXT("MaxHP-only change does not reveal HUD"), Model->TargetOpacity, 0.0f);
    Health.PlayerState = OtherState;
    Health.HP = 50.0f;
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Changed, Health);
    TestEqual(TEXT("Other player HP is ignored"), Model->TargetOpacity, 0.0f);
    Health.PlayerState = State;
    Health.HP = 75.0f;
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Changed, Health);
    AdvanceFade(0.2f);
    TestEqual(TEXT("Damage reveals HUD through router"), Model->HUDOpacity, 1.0f);
    AdvanceTime(0.0f);
    AdvanceTime(4.0f);
    Health.HP = 80.0f;
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Changed, Health);
    AdvanceTime(2.0f);
    TestEqual(TEXT("Healing resets hide deadline"), Model->TargetOpacity, 1.0f);
    Health.MaxHP = 250.0f;
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Changed, Health);
    AdvanceTime(3.1f);
    AdvanceFade(0.2f);
    TestEqual(TEXT("Same HP does not extend hide deadline"), Model->HUDOpacity, 0.0f);
    FTerPlayerAttackStartedMessage Message;
    Message.Character = OtherPawn;
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
    TestFalse(TEXT("Other player cannot reveal HUD"), Model->HUDOpacity == 1.0f);
    Message.Character = Pawn;
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
    AdvanceFade(0.1f);
    TestTrue(TEXT("Opacity fades halfway at 0.1 seconds"),
        FMath::IsNearlyEqual(Model->HUDOpacity, 0.5f));
    World->GetWorldSettings()->SetPauserPlayerState(State);
    AdvanceFade(1.0f);
    TestEqual(TEXT("World pause freezes HUD fade"), Model->HUDOpacity, 0.5f);
    TestEqual(TEXT("BP HUD delta is zero during world pause"),
        UTerHUDAnimationLibrary::GetHUDDeltaSeconds(World), 0.0f);
    World->GetWorldSettings()->SetPauserPlayerState(nullptr);
    AdvanceFade(0.1f);
    TestTrue(TEXT("Owner attack reveals HUD"), Model->HUDOpacity == 1.0f);
    // TimerManager는 프레임당 한 번만 처리하므로 테스트에서도 프레임을 진행한다.
    AdvanceTime(0.0f);
    AdvanceTime(4.0f);
    TestTrue(TEXT("Visible before five seconds"), Model->HUDOpacity == 1.0f);
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
    AdvanceTime(0.0f);
    AdvanceTime(2.0f);
    TestTrue(TEXT("New attack resets last attack deadline"), Model->HUDOpacity == 1.0f);
    AdvanceTime(3.1f);
    AdvanceFade(0.1f);
    TestTrue(TEXT("Hide also fades halfway"), FMath::IsNearlyEqual(Model->HUDOpacity, 0.5f));
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
    TestTrue(TEXT("Attack during fade preserves current opacity"),
        FMath::IsNearlyEqual(Model->HUDOpacity, 0.5f));
    AdvanceFade(0.1f);
    TestEqual(TEXT("Attack reverses fade toward visible"), Model->HUDOpacity, 1.0f);
    AdvanceTime(5.1f);
    AdvanceFade(0.2f);
    TestFalse(TEXT("Hidden five seconds after last attack"), Model->HUDOpacity == 1.0f);
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
    AdvanceFade(0.2f);
    TestTrue(TEXT("Attack after hiding reveals again"), Model->HUDOpacity == 1.0f);
    FTerLockOnTargetChangedMessage LockOn;
    LockOn.PlayerController = World->SpawnActor<APlayerController>();
    LockOn.TargetActor = OtherPawn;
    Router.BroadcastMessage(TerTargetInfoTags::Message_LockOn_TargetChanged, LockOn);
    TestFalse(TEXT("Other player's lock-on is ignored"), Model->bLockOnActive);
    LockOn.PlayerController = Controller;
    Router.BroadcastMessage(TerTargetInfoTags::Message_LockOn_TargetChanged, LockOn);
    TestTrue(TEXT("Owner lock-on holds HUD visible"), Model->bLockOnActive);
    TestFalse(TEXT("Lock-on clears inactivity timer"), World->GetTimerManager().IsTimerActive(Model->HideTimer));
    AdvanceTime(30.0f);
    AdvanceFade(0.2f);
    TestEqual(TEXT("HUD stays visible beyond hide delay while locked"), Model->HUDOpacity, 1.0f);
    Health.HP = 90.0f;
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Changed, Health);
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
    TestFalse(TEXT("HP and attack do not start hide timer while locked"),
        World->GetTimerManager().IsTimerActive(Model->HideTimer));
    LockOn.TargetActor = Pawn;
    Router.BroadcastMessage(TerTargetInfoTags::Message_LockOn_TargetChanged, LockOn);
    TestTrue(TEXT("Target switch keeps lock-on hold"), Model->bLockOnActive);
    LockOn.TargetActor = nullptr;
    Router.BroadcastMessage(TerTargetInfoTags::Message_LockOn_TargetChanged, LockOn);
    AdvanceTime(0.0f);
    AdvanceTime(4.9f);
    TestEqual(TEXT("Unlock keeps HUD during inactivity delay"), Model->TargetOpacity, 1.0f);
    AdvanceTime(0.2f);
    AdvanceFade(0.1f);
    TestTrue(TEXT("Unlock resumes normal fade-out"), FMath::IsNearlyEqual(Model->HUDOpacity, 0.5f));
    LockOn.TargetActor = OtherPawn;
    Router.BroadcastMessage(TerTargetInfoTags::Message_LockOn_TargetChanged, LockOn);
    AdvanceFade(0.1f);
    TestEqual(TEXT("Lock-on reverses an active fade-out"), Model->HUDOpacity, 1.0f);
    Model->StopListening();
    Router.BroadcastMessage(TerTargetInfoTags::Message_LockOn_TargetChanged, LockOn);
    TestFalse(TEXT("Stopped model ignores lock-on"), Model->bLockOnActive);
    Health.HP = 20.0f;
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Changed, Health);
    TestEqual(TEXT("Stopped model ignores HP changes"), Model->TargetOpacity, 0.0f);
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
    TestFalse(TEXT("Stopped model ignores attacks"), Model->HUDOpacity == 1.0f);
    TestTrue(TEXT("Can subscribe again"), Model->StartListening(Controller, 0.1f));
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Changed, Health);
    TestEqual(TEXT("Restart resets HP baseline"), Model->TargetOpacity, 0.0f);
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
    AdvanceFade(0.2f);
    AdvanceTime(0.0f);
    AdvanceTime(0.2f);
    AdvanceFade(0.2f);
    TestFalse(TEXT("BP custom hide delay applies"), Model->HUDOpacity == 1.0f);
    Model->StopListening();
    Instance->Shutdown();
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
