#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerUIMessages.h"
#include "UI/Viewmodel/TerPlayerCombatViewModel.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlayerCombatViewModelTest,
    "Ter.UI.PlayerCombat.MessagesAndLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerPlayerCombatViewModelTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
    Instance->InitializeStandalone();
    UWorld* World = Instance->GetWorld();
    UGameplayMessageSubsystem& Router = UGameplayMessageSubsystem::Get(World);
    TStrongObjectPtr<UTerPlayerCombatViewModel> Model(NewObject<UTerPlayerCombatViewModel>());

    TestFalse(TEXT("Null context is rejected"), Model->StartListening(nullptr));
    TestFalse(TEXT("Object without a world is rejected"), Model->StartListening(Model.Get()));
    TestTrue(TEXT("Valid world subscribes"), Model->StartListening(World));

    int32 InputNotifications = 0;
    Model->AddFieldValueChangedDelegate(
        UTerPlayerCombatViewModel::FFieldNotificationClassDescriptor::AttackInputs,
        INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateLambda(
            [&InputNotifications](UObject*, UE::FieldNotification::FFieldId)
            {
                ++InputNotifications;
            }));

    FTerPlayerUIAttackStackMessage Stack;
    Stack.Inputs = {ETerAttackInput::Weak, ETerAttackInput::Strong};
    Router.BroadcastMessage(TerPlayerTags::UI_AttackStack_Changed, Stack);
    TestTrue(TEXT("Input order is preserved"), Model->AttackInputs == Stack.Inputs);
    TestEqual(TEXT("Input count is updated"), Model->AttackInputCount, 2);
    const FLinearColor WeakColor(FColor(0x1C, 0x5C, 0x7C));
    const FLinearColor StrongColor(FColor(0x7B, 0x1A, 0x20));
    TestTrue(TEXT("Input colors follow input order"),
        Model->AttackInputColors == TArray<FLinearColor>{WeakColor, StrongColor});
    TestTrue(TEXT("Blend color averages input colors"),
        Model->AttackInputBlendColor.Equals((WeakColor + StrongColor) / 2.0f));
    TestEqual(TEXT("Input change emits FieldNotify"), InputNotifications, 1);
    TestTrue(TEXT("Repeated subscription succeeds"), Model->StartListening(World));
    TestEqual(TEXT("Repeated subscription preserves state"), Model->AttackInputCount, 2);
    Stack.Inputs = {ETerAttackInput::Strong};
    Router.BroadcastMessage(TerPlayerTags::UI_AttackStack_Changed, Stack);
    TestEqual(TEXT("Repeated subscription does not duplicate notifications"), InputNotifications, 2);
    Router.BroadcastMessage(TerPlayerTags::UI_AttackStack_Changed, Stack);
    TestEqual(TEXT("Unchanged inputs do not emit FieldNotify"), InputNotifications, 2);
    Stack.Inputs = {ETerAttackInput::Weak, ETerAttackInput::Strong};

    Router.BroadcastMessage(TerPlayerTags::UI_AttackStack_Reset, FTerPlayerUIEmptyMessage());
    TestTrue(TEXT("Reset clears input array"), Model->AttackInputs.IsEmpty());
    TestEqual(TEXT("Reset clears input count"), Model->AttackInputCount, 0);
    TestTrue(TEXT("Reset clears input colors"), Model->AttackInputColors.IsEmpty());
    TestTrue(TEXT("Reset clears blend color"), Model->AttackInputBlendColor == FLinearColor::Transparent);

    FTerPlayerUIBurstProgressMessage Progress;
    Progress.Progress = 0.5f;
    Router.BroadcastMessage(TerPlayerTags::UI_Burst_ProgressChanged, Progress);
    TestEqual(TEXT("Progress before start is ignored"), Model->BurstChargeProgress, 0.0f);
    Router.BroadcastMessage(TerPlayerTags::UI_Burst_ChargeStarted, FTerPlayerUIEmptyMessage());
    TestTrue(TEXT("Start enables charging"), Model->bIsBurstCharging);
    TestEqual(TEXT("Opacity starts hidden"), Model->BurstOpacity, 0.0f);
    FTSTicker::GetCoreTicker().Tick(0.1f);
    TestEqual(TEXT("Opacity fades in over 0.2s"), Model->BurstOpacity, 0.5f);
    FTSTicker::GetCoreTicker().Tick(0.2f);
    TestEqual(TEXT("Opacity reaches one"), Model->BurstOpacity, 1.0f);
    Router.BroadcastMessage(TerPlayerTags::UI_Burst_ProgressChanged, Progress);
    TestEqual(TEXT("Progress is received"), Model->BurstChargeProgress, 0.5f);
    Progress.Progress = 2.0f;
    Router.BroadcastMessage(TerPlayerTags::UI_Burst_ProgressChanged, Progress);
    TestEqual(TEXT("Progress clamps to one"), Model->BurstChargeProgress, 1.0f);
    TestTrue(TEXT("Full progress waits for end"), Model->bIsBurstCharging);
    Progress.Progress = -1.0f;
    Router.BroadcastMessage(TerPlayerTags::UI_Burst_ProgressChanged, Progress);
    TestEqual(TEXT("Negative progress clamps to zero"), Model->BurstChargeProgress, 0.0f);
    Progress.Progress = std::numeric_limits<float>::quiet_NaN();
    Router.BroadcastMessage(TerPlayerTags::UI_Burst_ProgressChanged, Progress);
    TestEqual(TEXT("Nonfinite progress is safe"), Model->BurstChargeProgress, 0.0f);

    FTerPlayerUIBurstEndedMessage Ended;
    Ended.bBurstExecuted = true;
    Router.BroadcastMessage(TerPlayerTags::UI_Burst_ChargeEnded, Ended);
    TestFalse(TEXT("End disables charging"), Model->bIsBurstCharging);
    TestTrue(TEXT("Execution result is retained"), Model->bBurstExecuted);
    FTSTicker::GetCoreTicker().Tick(0.1f);
    TestEqual(TEXT("Opacity fades out over 0.2s"), Model->BurstOpacity, 0.5f);
    FTSTicker::GetCoreTicker().Tick(0.2f);
    TestEqual(TEXT("Opacity reaches zero"), Model->BurstOpacity, 0.0f);
    Progress.Progress = 0.8f;
    Router.BroadcastMessage(TerPlayerTags::UI_Burst_ProgressChanged, Progress);
    TestEqual(TEXT("Late progress does not reopen charge"), Model->BurstChargeProgress, 0.0f);
    Router.BroadcastMessage(TerPlayerTags::UI_Burst_ChargeStarted, FTerPlayerUIEmptyMessage());
    TestFalse(TEXT("Next start clears previous result"), Model->bBurstExecuted);
    Router.BroadcastMessage(TerPlayerTags::UI_Burst_ChargeEnded, FTerPlayerUIBurstEndedMessage());
    TestFalse(TEXT("Cancellation reports no execution"), Model->bBurstExecuted);

    Model->StopListening();
    Model->StopListening();
    Router.BroadcastMessage(TerPlayerTags::UI_AttackStack_Changed, Stack);
    Router.BroadcastMessage(TerPlayerTags::UI_Burst_ChargeStarted, FTerPlayerUIEmptyMessage());
    TestEqual(TEXT("Stopped model ignores input messages"), Model->AttackInputCount, 0);
    TestFalse(TEXT("Stopped model ignores charge messages"), Model->bIsBurstCharging);
    TestTrue(TEXT("Model can subscribe again"), Model->StartListening(World));
    Router.BroadcastMessage(TerPlayerTags::UI_AttackStack_Changed, Stack);
    TestEqual(TEXT("Resubscription receives messages"), Model->AttackInputCount, 2);
    Model->StopListening();

    Instance->Shutdown();
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
