#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "Components/CapsuleComponent.h"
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
    UTerTargetInfoViewModel* Info = NewObject<UTerTargetInfoViewModel>();
    Info->Initialize(First, nullptr, FText::GetEmpty(), {});
    UTerTargetInfoWidget* HUD = NewObject<UTerArmorInfoWidget>();
    HUD->TargetViewModel = Info;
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
        HUD->GetTargetViewModel(), Info);

    // 대상 변경 메시지는 소유 플레이어가 같을 때만 반영하고, 받은 TargetVM으로 기존 경로를 탄다.
    UTerTargetInfoViewModel* SecondInfo = NewObject<UTerTargetInfoViewModel>();
    SecondInfo->Initialize(Second, nullptr, FText::GetEmpty(), {});
    APlayerController* OtherPlayer = World->SpawnActor<APlayerController>();
    FTerLockOnTargetChangedMessage Message;
    Message.PlayerController = OtherPlayer;
    Message.TargetActor = Second;
    Message.TargetViewModel = SecondInfo;
    HUD->HandleLockOnTargetChangedMessage(FGameplayTag(), Message);
    TestEqual(TEXT("Other player's message is ignored"), HUD->GetLockOnTarget(), Info);
    Message.PlayerController = HUD->GetOwningPlayer();
    HUD->HandleLockOnTargetChangedMessage(FGameplayTag(), Message);
    TestEqual(TEXT("Owner message targets the view model source"), HUD->GetLockOnTarget(), SecondInfo);
    TestEqual(TEXT("Owner message keeps the received view model"),
        HUD->GetTargetViewModel(), SecondInfo);
    TestTrue(TEXT("Message enables the HUD"), HUD->bTargetInfoEnabled);
    TestTrue(TEXT("Unvisited target plays full entry"), HUD->bLockOnEntryPending);
    HUD->ScanElapsed = 0.25f;
    Message.SelectedArmorEntryId = TEXT("Left_Arm");
    HUD->HandleLockOnTargetChangedMessage(FGameplayTag(), Message);
    TestEqual(TEXT("Armor selection preserves entry progress"), HUD->ScanElapsed, 0.25f);
    TestTrue(TEXT("Armor selection does not skip unfinished entry"), HUD->bLockOnEntryPending);
    TestEqual(TEXT("Armor selection updates view model"), SecondInfo->SelectedArmorEntryId,
        FName(TEXT("Left_Arm")));
    HUD->PlayTargetChangeAnimation();
    const float SettledElapsed = HUD->ScanElapsed;
    Message.SelectedArmorEntryId = TEXT("Right_Arm");
    HUD->HandleLockOnTargetChangedMessage(FGameplayTag(), Message);
    TestEqual(TEXT("Armor selection does not restart completed entry"), HUD->ScanElapsed, SettledElapsed);
    TestFalse(TEXT("Armor selection keeps completed entry settled"), HUD->bLockOnEntryPending);
    Message.TargetActor = First;
    Message.TargetViewModel = Info;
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
    // R2: 후보는 락온 대상 인터페이스 구현 Actor만, HUD VM은 Provider가 LockOn 소유로 만든다.
    ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>();
    APawn* PlainPawn = World->SpawnActor<APawn>();
    UTerLockOnComponent* Seeker = NewObject<UTerLockOnComponent>();
    TestTrue(TEXT("Interface target is a candidate"), Seeker->IsLockOnCandidate(Boss));
    TestFalse(TEXT("Plain pawn without interface is not a candidate"), Seeker->IsLockOnCandidate(PlainPawn));
    TestFalse(TEXT("Plain actor without interface is not a candidate"), Seeker->IsLockOnCandidate(First));
    Seeker->SetLockOnTarget(Boss);
    UTerTargetInfoViewModel* BossViewModel = Seeker->TargetViewModel;
    TestNotNull(TEXT("Provider target creates a view model"), BossViewModel);
    TestTrue(TEXT("View model is owned by the lock-on component"), BossViewModel && BossViewModel->GetOuter() == Seeker);
    TestTrue(TEXT("View model points at the target"), BossViewModel && BossViewModel->GetTargetActor() == Boss);
    Seeker->SetLockOnTarget(Boss);
    TestEqual(TEXT("Same target keeps the view model"), Seeker->TargetViewModel.Get(), BossViewModel);
    Seeker->SetLockOnTarget(First);
    TestNull(TEXT("Target without provider has no view model"), Seeker->TargetViewModel.Get());
    Seeker->SetLockOnTarget(nullptr);
    TestNull(TEXT("Release clears the view model"), Seeker->TargetViewModel.Get());

    // R2-fix D17: 해제 직후 같은 대상 재락온은 직전 VM을 재사용하고, 다른 대상은 새 VM을 만든다.
    Seeker->SetLockOnTarget(Boss);
    UTerTargetInfoViewModel* FirstLockViewModel = Seeker->TargetViewModel;
    Seeker->SetLockOnTarget(nullptr);
    Seeker->SetLockOnTarget(Boss);
    TestEqual(TEXT("Re-locking the same target reuses the previous view model"),
        Seeker->TargetViewModel.Get(), FirstLockViewModel);
    UTerTargetInfoWidget* ReuseHUD = NewObject<UTerArmorInfoWidget>();
    ReuseHUD->SetLockOnTarget(FirstLockViewModel);
    ReuseHUD->TextRevealElapsed = 0.1f;
    ReuseHUD->SetLockOnTarget(Seeker->TargetViewModel);
    TestEqual(TEXT("Reused view model keeps the HUD state instead of restarting"),
        ReuseHUD->TextRevealElapsed, 0.1f);
    ACrunchBossCharacter* OtherBoss = World->SpawnActor<ACrunchBossCharacter>();
    Seeker->SetLockOnTarget(nullptr);
    Seeker->SetLockOnTarget(OtherBoss);
    TestTrue(TEXT("Different target gets a new view model"),
        Seeker->TargetViewModel.Get() && Seeker->TargetViewModel.Get() != FirstLockViewModel
        && Seeker->TargetViewModel->GetTargetActor() == OtherBoss);
    Seeker->SetLockOnTarget(Boss);
    TestTrue(TEXT("Switching back without release creates a fresh view model"),
        Seeker->TargetViewModel.Get() != FirstLockViewModel);

    // R2-fix D6: 소켓이 없거나 무효면 캡슐 높이 비율, 위치 전달은 인터페이스 반환값을 따른다.
    Boss->LockOnHeightRatio = 0.5f;
    Boss->LockOnSocketName = TEXT("NoSuchSocket");
    FVector AimLocation;
    TestTrue(TEXT("Living boss exposes a lock-on location"), Boss->TryGetLockOnLocation(AimLocation));
    const UCapsuleComponent* Capsule = Boss->GetCapsuleComponent();
    TestTrue(TEXT("Invalid socket falls back to capsule height ratio"), AimLocation.Equals(
        Capsule->GetComponentLocation() + FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight() * 0.5f, 0.01));
    FVector CameraLocation;
    TestTrue(TEXT("Lock-on location forwards the interface result"),
        Seeker->GetLockOnTargetLocation(CameraLocation) && CameraLocation.Equals(AimLocation, 0.01));
    World->DestroyWorld(false);
    return true;
}
#endif
