#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerAttackMessage.h"
#include "Player/TerPlayerTags.h"
#include "TimerManager.h"
#include "UI/Viewmodel/TerCombatHUDViewModel.h"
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
    APawn* Pawn = World->SpawnActor<APawn>();
    APawn* OtherPawn = World->SpawnActor<APawn>();
    Controller->Possess(Pawn);
    TStrongObjectPtr<UTerCombatHUDViewModel> Model(NewObject<UTerCombatHUDViewModel>());
    TestFalse(TEXT("Null owner rejected"), Model->StartListening(nullptr));
    TestTrue(TEXT("Owner subscribes"), Model->StartListening(Controller));
    TestFalse(TEXT("HUD starts hidden"), Model->HUDOpacity == 1.0f);
    UGameplayMessageSubsystem& Router = UGameplayMessageSubsystem::Get(Controller);
    // 페이드 시간은 테스트가 직접 진행하여 프레임 속도와 무관하게 중간 값을 확인한다.
    const auto AdvanceFade = [&Model](float Seconds)
    {
        FTSTicker::GetCoreTicker().RemoveTicker(Model->FadeHandle);
        Model->FadeHandle.Reset();
        Model->TickHUDOpacity(Seconds);
    };
    FTerPlayerAttackStartedMessage Message;
    Message.Character = OtherPawn;
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
    TestFalse(TEXT("Other player cannot reveal HUD"), Model->HUDOpacity == 1.0f);
    Message.Character = Pawn;
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
    AdvanceFade(0.1f);
    TestTrue(TEXT("Opacity fades halfway at 0.1 seconds"),
        FMath::IsNearlyEqual(Model->HUDOpacity, 0.5f));
    AdvanceFade(0.1f);
    TestTrue(TEXT("Owner attack reveals HUD"), Model->HUDOpacity == 1.0f);
    // TimerManager는 프레임당 한 번만 처리하므로 테스트에서도 프레임을 진행한다.
    const auto AdvanceTime = [World](float Seconds)
    {
        ++GFrameCounter;
        World->GetTimerManager().Tick(Seconds);
    };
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
    Model->StopListening();
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
    TestFalse(TEXT("Stopped model ignores attacks"), Model->HUDOpacity == 1.0f);
    TestTrue(TEXT("Can subscribe again"), Model->StartListening(Controller, 0.1f));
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
