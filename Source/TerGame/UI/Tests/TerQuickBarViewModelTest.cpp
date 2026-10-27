#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Items/QuickBar/TerQuickBarTypes.h"
#include "Items/TerItemTags.h"
#include "Player/TerPlayerState.h"
#include "UI/Viewmodel/TerQuickBarViewModel.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerQuickBarViewModelTest,
    "Ter.UI.QuickBar.SnapshotAndOwner",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerQuickBarViewModelTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
    Instance->InitializeStandalone();
    UWorld* World = Instance->GetWorld();
    APlayerController* Controller = World->SpawnActor<APlayerController>();
    ATerPlayerState* State = World->SpawnActor<ATerPlayerState>();
    ATerPlayerState* OtherState = World->SpawnActor<ATerPlayerState>();
    Controller->SetPlayerState(State);
    UGameplayMessageSubsystem& Router = UGameplayMessageSubsystem::Get(Controller);
    FTerQuickBarChangedMessage Message;
    Message.PlayerState = State;
    Message.SlotIndex = 0;
    Message.Quantity = 1;
    Message.RemainingUses = 3;
    int32 Requests = 0;
    FGameplayMessageListenerHandle Reply = Router.RegisterListener<FTerQuickBarStateRequest>(
        TerItemTags::Message_QuickBarStateRequest,
        [&Router, &Message, &Requests, Controller](FGameplayTag, const FTerQuickBarStateRequest& Request)
        {
            if (Request.PlayerController == Controller)
            {
                ++Requests;
                Message.SlotIndex = Request.SlotIndex;
                Router.BroadcastMessage(TerItemTags::Message_QuickBarChanged, Message);
            }
        });
    TStrongObjectPtr<UTerQuickBarViewModel> Model(NewObject<UTerQuickBarViewModel>());
    TestFalse(TEXT("Null owner rejected"), Model->StartListening(nullptr));
    TestFalse(TEXT("Invalid slot rejected"), Model->StartListening(Controller, 2));
    TestTrue(TEXT("Owner starts listening"), Model->StartListening(Controller, 0));
    TestEqual(TEXT("Initial state requested through router"), Requests, 1);
    TestEqual(TEXT("Charges, not stack quantity, are displayed"), Model->RemainingUses, 3);
    Message.PlayerState = OtherState;
    Message.RemainingUses = 99;
    Router.BroadcastMessage(TerItemTags::Message_QuickBarChanged, Message);
    TestEqual(TEXT("Other player ignored"), Model->RemainingUses, 3);
    Message.PlayerState = State;
    Message.SlotIndex = 1;
    Router.BroadcastMessage(TerItemTags::Message_QuickBarChanged, Message);
    TestEqual(TEXT("Other slot ignored"), Model->RemainingUses, 3);
    Message.SlotIndex = 0;
    Message.RemainingUses = 2;
    Router.BroadcastMessage(TerItemTags::Message_QuickBarChanged, Message);
    TestEqual(TEXT("Use updates count"), Model->RemainingUses, 2);
    Message.RemainingUses = 0;
    Router.BroadcastMessage(TerItemTags::Message_QuickBarChanged, Message);
    TestEqual(TEXT("Empty potion displays zero"), Model->RemainingUses, 0);
    Message.RemainingUses = 5;
    Router.BroadcastMessage(TerItemTags::Message_QuickBarChanged, Message);
    TestEqual(TEXT("Refill updates count"), Model->RemainingUses, 5);
    Model->StopListening();
    Router.BroadcastMessage(TerItemTags::Message_QuickBarChanged, Message);
    TestEqual(TEXT("Stopped model ignores updates"), Model->RemainingUses, 0);
    TestTrue(TEXT("Slot can be changed on restart"), Model->StartListening(Controller, 1));
    TestEqual(TEXT("Restart requests another snapshot"), Requests, 2);
    TestEqual(TEXT("Restart receives new slot state"), Model->RemainingUses, 5);
    Controller->SetPlayerState(OtherState);
    Message.RemainingUses = 1;
    Router.BroadcastMessage(TerItemTags::Message_QuickBarChanged, Message);
    TestEqual(TEXT("Old PlayerState messages ignored after replacement"), Model->RemainingUses, 5);
    Model->StopListening();
    Reply.Unregister();
    Instance->Shutdown();
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
