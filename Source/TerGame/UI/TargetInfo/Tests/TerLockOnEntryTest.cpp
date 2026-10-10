#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Player/Component/TerLockOnComponent.h"
#include "UI/TargetInfo/TerTargetInfoComponent.h"
#include "UI/TargetInfo/TerTargetInfoWidget.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"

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
    World->DestroyWorld(false);
    return true;
}
#endif
