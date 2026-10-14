#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Player/Component/TerLockOnComponent.h"
#include "UI/TargetInfo/TerTargetInfoComponent.h"
#include "UI/TargetInfo/TerTargetInfoMessages.h"
#include "UI/TargetInfo/TerTargetInfoWidget.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLockOnEntryTest, "Ter.UI.TargetInfo.LockOnEntry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerLockOnEntryTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AActor* First = World->SpawnActor<AActor>();
    AActor* Second = World->SpawnActor<AActor>();
    UTerLockOnComponent* Owner = NewObject<UTerLockOnComponent>();
    UTerLockOnComponent* OtherOwner = NewObject<UTerLockOnComponent>();
    UTerTargetInfoComponent* Info = NewObject<UTerTargetInfoComponent>(First);
    UTerTargetInfoWidget* HUD = NewObject<UTerArmorInfoWidget>();
    HUD->LockOnTarget = Info;
    HUD->bTargetInfoEnabled = true;
    HUD->ScreenBounds = FBox2D(FVector2D(100, 100), FVector2D(400, 500));

    Owner->SetLockOnTarget(First);
    TestFalse(TEXT("Selection is not entry completion"), Owner->IsLockOnComplete());
    Owner->SetLockOnTarget(nullptr);
    Owner->CompleteLockOnEntry(First);
    TestFalse(TEXT("Canceled entry cannot record completion"), Owner->HasCompletedLockOnEntry(First));
    Owner->SetLockOnTarget(Second);
    Owner->CompleteLockOnEntry(First);
    TestFalse(TEXT("Previous target notification is ignored"), Owner->IsLockOnComplete());

    HUD->PlayLockOnAnimation();
    const float CompleteTime = HUD->GetScanEraseStartTime();
    HUD->UpdateMarker(CompleteTime - 0.001f);
    TestTrue(TEXT("Entry remains pending before shrink"), HUD->bLockOnEntryPending);
    HUD->UpdateMarker(0.002f);
    TestFalse(TEXT("Shrink entry emits completion"), HUD->bLockOnEntryPending);
    Owner->CompleteLockOnEntry(Second);
    Owner->CompleteLockOnEntry(Second);
    TestEqual(TEXT("Duplicate completion has one record"), Owner->CompletedLockOnTargets.Num(), 1);
    Owner->SetLockOnTarget(nullptr);
    Owner->SetLockOnTarget(Second);
    TestTrue(TEXT("Completed monster immediately locks on again"), Owner->IsLockOnComplete());
    OtherOwner->SetLockOnTarget(Second);
    TestFalse(TEXT("Another owner has independent history"), OtherOwner->IsLockOnComplete());
    Owner->SetLockOnTarget(First);
    TestFalse(TEXT("Switching to unseen monster requires entry"), Owner->IsLockOnComplete());

    HUD->PlayTargetChangeAnimation();
    TestFalse(TEXT("Visited target skips marker entry"), HUD->bLockOnEntryPending);
    HUD->PlayLockOnAnimation();
    HUD->UpdateMarker(CompleteTime + 10.0f);
    TestFalse(TEXT("Large frame delta does not miss completion"), HUD->bLockOnEntryPending);

    UTerTargetInfoWidget* Armor = NewObject<UTerArmorInfoWidget>();
    Armor->ParentHUD = HUD;
    Armor->bTargetInfoEnabled = true;
    HUD->ArmorWidgets.Add(Armor);
    HUD->LeaderBlinkDuration = 0.3f;
    Armor->LeaderBlinkDuration = 0.3f;
    HUD->HideLockOnTarget();
    Armor->ToggleDelay = 0.2f;
    TestEqual(TEXT("Hide retains target until animation ends"), HUD->GetLockOnTarget(), Info);
    TestEqual(TEXT("Hide retains armor widgets"), HUD->ArmorWidgets.Num(), 1);
    TestFalse(TEXT("Hide cancels entry completion"), HUD->bLockOnEntryPending);
    HUD->UpdateToggleAnimation(0.075f);
    TestTrue(TEXT("Hide blink goes dark"), HUD->GetRenderOpacity() < 0.01f);
    HUD->UpdateToggleAnimation(0.075f);
    TestTrue(TEXT("Hide blink lights up again"), HUD->GetRenderOpacity() > 0.4f);
    HUD->UpdateToggleAnimation(0.2f);
    TestEqual(TEXT("Parent waits for delayed armor"), HUD->GetLockOnTarget(), Info);
    Armor->UpdateToggleAnimation(1.0f);
    HUD->UpdateToggleAnimation(0.0f);
    TestNull(TEXT("Hide completion releases target"), HUD->GetLockOnTarget());
    TestEqual(TEXT("Hide completion removes armor"), HUD->ArmorWidgets.Num(), 0);

    HUD->SetLockOnTarget(Info);
    HUD->SetTargetInfoEnabled(true);
    HUD->HideLockOnTarget();
    HUD->SetLockOnTarget(Info);
    HUD->SetTargetInfoEnabled(true);
    HUD->UpdateToggleAnimation(1.0f);
    TestEqual(TEXT("Reacquisition cancels deferred clear"), HUD->GetLockOnTarget(), Info);
    TestEqual(TEXT("Direct target path keeps the target view model"),
        HUD->GetTargetViewModel(), Info->GetTargetViewModel());

    // 대상 변경 메시지는 소유 플레이어가 같을 때만 반영하고, VM의 원천 컴포넌트로 기존 경로를 탄다.
    UTerTargetInfoComponent* SecondInfo = NewObject<UTerTargetInfoComponent>(Second);
    APlayerController* OtherPlayer = World->SpawnActor<APlayerController>();
    FTerLockOnTargetChangedMessage Message;
    Message.PlayerController = OtherPlayer;
    Message.TargetActor = Second;
    Message.TargetViewModel = SecondInfo->GetTargetViewModel();
    HUD->HandleLockOnTargetChangedMessage(FGameplayTag(), Message);
    TestEqual(TEXT("Other player's message is ignored"), HUD->GetLockOnTarget(), Info);
    Message.PlayerController = HUD->GetOwningPlayer();
    HUD->HandleLockOnTargetChangedMessage(FGameplayTag(), Message);
    TestEqual(TEXT("Owner message targets the view model source"), HUD->GetLockOnTarget(), SecondInfo);
    TestEqual(TEXT("Owner message keeps the received view model"),
        HUD->GetTargetViewModel(), SecondInfo->GetTargetViewModel());
    TestTrue(TEXT("Message enables the HUD"), HUD->bTargetInfoEnabled);
    TestTrue(TEXT("Unvisited target plays full entry"), HUD->bLockOnEntryPending);
    Message.TargetActor = First;
    Message.TargetViewModel = Info->GetTargetViewModel();
    Message.bHasCompletedEntry = true;
    HUD->HandleLockOnTargetChangedMessage(FGameplayTag(), Message);
    TestEqual(TEXT("Switch message changes target"), HUD->GetLockOnTarget(), Info);
    TestFalse(TEXT("Visited target skips full entry"), HUD->bLockOnEntryPending);
    Message.TargetActor = nullptr;
    Message.TargetViewModel = nullptr;
    HUD->HandleLockOnTargetChangedMessage(FGameplayTag(), Message);
    HUD->UpdateToggleAnimation(1.0f);
    TestNull(TEXT("Release message clears target after hide"), HUD->GetLockOnTarget());
    TestNull(TEXT("Release message clears view model after hide"), HUD->GetTargetViewModel());

    // 입장 완료 메시지는 같은 소유 플레이어일 때만 현재 대상의 완료로 기록한다.
    UTerLockOnComponent* Receiver = NewObject<UTerLockOnComponent>();
    Receiver->SetLockOnTarget(First);
    FTerLockOnEntryCompletedMessage Completed;
    Completed.PlayerController = OtherPlayer;
    Completed.TargetActor = First;
    Receiver->HandleEntryCompletedMessage(FGameplayTag(), Completed);
    TestFalse(TEXT("Other player's completion is ignored"), Receiver->HasCompletedLockOnEntry(First));
    Completed.PlayerController = nullptr;
    Receiver->HandleEntryCompletedMessage(FGameplayTag(), Completed);
    TestTrue(TEXT("Owner completion records the current target"), Receiver->HasCompletedLockOnEntry(First));
    World->DestroyWorld(false);
    return true;
}
#endif
