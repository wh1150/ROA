#include "Camera/Modifier/TerCameraModifier_DodgeRadar.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "RenderingThread.h"
#include "Physics/TerPhysics.h"
#include "VFX/TerDodgeRadarLabelActor.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDodgeRadarRuntimeTest, "Ter.Camera.DodgeRadar.Runtime",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDodgeRadarRuntimeTest::RunTest(const FString& Parameters)
{
    UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Ter/VFX/Movement/DodgeRadar/Materials/MI_TerDodgeRadarPP.MI_TerDodgeRadarPP"));
    if (!TestNotNull(TEXT("Radar material is authored"), Parent))
    {
        return false;
    }
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    APlayerController* Player = World->SpawnActor<APlayerController>();
    ACharacter* Pawn = World->SpawnActor<ACharacter>();
    Player->Possess(Pawn);
    APlayerCameraManager* Camera = World->SpawnActor<APlayerCameraManager>();
    Player->PlayerCameraManager = Camera;
    Camera->InitializeFor(Player);
    UTerCameraModifier_DodgeRadar* Effect = Cast<UTerCameraModifier_DodgeRadar>(
        Camera->AddNewCameraModifier(UTerCameraModifier_DodgeRadar::StaticClass()));
    FTerDodgeRadarSettings Settings;
    Settings.Material = Parent;
    Settings.bEnabled = false;
    Effect->Play(Pawn, Settings);
    TestTrue(TEXT("Disabled radar stays idle"), Effect->IsDisabled());
    TestNull(TEXT("Disabled radar does not create a material"), Effect->Material.Get());
    TestNull(TEXT("Disabled radar does not create a texture"), Effect->TargetTexture.Get());
    TestTrue(TEXT("Disabled radar does not create labels"), Effect->DistanceLabels.IsEmpty());
    Settings.bEnabled = true;
    Effect->Play(Pawn, Settings);
    FMinimalViewInfo View;
    Effect->ModifyCamera(0.0f, View);
    TestNotNull(TEXT("Rings work without enemies"), Effect->Material.Get());
    TestEqual(TEXT("Empty target data still has a valid texture"), Effect->TextureWidth, 1);
    TestEqual(TEXT("Meters are converted to centimeters"),
        Effect->Material->K2_GetVectorParameterValue(TEXT("RingRadii")), FLinearColor(300.0f, 600.0f, 1000.0f));

    // 실제 게임 BP의 Enemy 채널을 공간 검색해야 한다. 수동 캐시 주입 테스트만으로는 이 경로를 검증할 수 없다.
    UClass* BossClass = LoadClass<APawn>(nullptr,
        TEXT("/Game/Ter/Boss/Crunch/BP_BossCrunch.BP_BossCrunch_C"));
    if (TestNotNull(TEXT("Real boss Blueprint is available"), BossClass))
    {
        FActorSpawnParameters SpawnParameters;
        SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        APawn* Boss = World->SpawnActor<APawn>(BossClass, FVector(400.0f, 0.0f, 200.0f),
            FRotator::ZeroRotator, SpawnParameters);
        if (TestNotNull(TEXT("Real boss is spawned for spatial query"), Boss))
        {
            const ACharacter* BossCharacter = Cast<ACharacter>(Boss);
            TestEqual(TEXT("Boss uses project Enemy channel"),
                BossCharacter->GetCapsuleComponent()->GetCollisionObjectType(), TerObjectType::Enemy);
            Effect->RefreshTargets(UTerCameraModifier_DodgeRadar::GetFeetLocation(Pawn));
            TestTrue(TEXT("Spatial query discovers the real Enemy-channel boss"),
                Effect->Targets.ContainsByPredicate([Boss](const UTerCameraModifier_DodgeRadar::FTrackedTarget& Target)
                {
                    return Target.Pawn.Get() == Boss;
                }));
            Effect->UpdateTargetTexture();
            TestTrue(TEXT("Discovered boss reaches indicator data"), Effect->LastTargetCount >= 1);
            Boss->Destroy();
        }
    }
    Effect->Targets.Reset();

    // 검색 완료 후 캐시를 가정해 데이터 포장/확장을 확인한다. 대상 수를 고정 개수로 잘라내지 않는다.
    TArray<ACharacter*> Enemies;
    for (int32 Index = 0; Index < 9; ++Index)
    {
        ACharacter* Enemy = World->SpawnActor<ACharacter>();
        Enemy->SetActorLocation(FVector(200.0f + Index * 100.0f, 100.0f, 200.0f));
        Enemies.Add(Enemy);
        Effect->Targets.Add({Enemy, nullptr});
    }
    Effect->UpdateTargetTexture();
    TestEqual(TEXT("Texture grows to fit every cached target"), Effect->TextureWidth, 16);
    TestEqual(TEXT("All enemies are supplied to shader"), Effect->LastTargetCount, 9);
    const FVector Feet = UTerCameraModifier_DodgeRadar::GetFeetLocation(Enemies[0]) - Effect->TextureOrigin;
    TestTrue(TEXT("Indicator endpoint uses capsule bottom"),
        FMath::IsNearlyEqual(Effect->TargetPixels[0].Z, float(Feet.Z)));
    Pawn->SetActorLocation(FVector(50.0f, 0.0f, 100.0f));
    Effect->ModifyCamera(0.0f, View);
    TestEqual(TEXT("Ring center follows player feet"), Effect->LastPlayerCenter,
        UTerCameraModifier_DodgeRadar::GetFeetLocation(Pawn));
    Enemies[0]->Destroy();
    Effect->UpdateTargetTexture();
    TestEqual(TEXT("Destroyed enemy indicator is cleared"), Effect->TargetPixels[0].W, 0.0f);

    // 실제 BP 구성으로 회피 대상 기준 배치, 독립 오프셋, 카메라 회전을 검증한다.
    UClass* LabelClass = LoadClass<ATerDodgeRadarLabelActor>(nullptr,
        TEXT("/Game/Ter/VFX/Movement/DodgeRadar/BP_DodgeRadarDistanceLabel.BP_DodgeRadarDistanceLabel_C"));
    if (TestNotNull(TEXT("Distance text Blueprint is authored"), LabelClass))
    {
        AActor* Floor = World->SpawnActor<AActor>();
        UBoxComponent* FloorBox = NewObject<UBoxComponent>(Floor);
        Floor->SetRootComponent(FloorBox);
        FloorBox->SetBoxExtent(FVector(2000.0f, 2000.0f, 10.0f));
        FloorBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        FloorBox->SetCollisionObjectType(ECC_WorldStatic);
        FloorBox->RegisterComponent();
        Floor->SetActorLocation(FVector(0.0f, 0.0f, -10.0f));
        Settings.DistanceLabelClass = LabelClass;
        ACharacter* DodgeTarget = Enemies[1];
        DodgeTarget->SetActorLocation(Pawn->GetActorLocation() + FVector(0.0, 1200.0, 0.0));
        Effect->Play(Pawn, Settings, DodgeTarget);
        TArray<FVector> TextOffsets;
        for (const auto& Entry : Effect->DistanceLabels)
        {
            const UTextRenderComponent* Text = Entry.Actor->FindComponentByClass<UTextRenderComponent>();
            TextOffsets.Add(Text->GetRelativeLocation());
        }
        const FVector LabelCamera(-500.0, 350.0, 400.0);
        Effect->UpdateDistanceLabels(Effect->GetFeetLocation(Pawn), FVector(1.0), LabelCamera, true);
        TestEqual(TEXT("Each ring has front and back labels"), Effect->DistanceLabels.Num(), 6);
        for (int32 Index = 0; Index < Effect->DistanceLabels.Num(); ++Index)
        {
            ATerDodgeRadarLabelActor* Label = Effect->DistanceLabels[Index].Actor.Get();
            if (!TestNotNull(TEXT("Label actor was created"), Label))
            {
                continue;
            }
            TestFalse(TEXT("Finished ring label is visible"), Label->IsHidden());
            TestTrue(TEXT("Label is three meters above actual ground"),
                FMath::IsNearlyEqual(Label->GetActorLocation().Z, 300.0, 0.01));
            const double Radius = Settings.RingRadiiMeters[Index / 2] * 100.0;
            TestTrue(TEXT("Label lies on its ring"),
                FMath::IsNearlyEqual(FVector::Dist2D(Label->GetActorLocation(), Pawn->GetActorLocation()), Radius, 0.01));
            const FVector ExpectedAnchor = Effect->GetFeetLocation(Pawn)
                + FVector::RightVector * (Index % 2 == 0 ? Radius : -Radius);
            TestTrue(TEXT("Ring anchor uses attacker direction instead of pawn facing"),
                FVector::Dist2D(Label->GetActorLocation(), ExpectedAnchor) < 0.01);
            const UTextRenderComponent* Text = Label->FindComponentByClass<UTextRenderComponent>();
            TestTrue(TEXT("BP text receives ring distance"), Text
                && Text->Text.ToString() == FString::Printf(TEXT("%dm"), int32(Settings.RingRadiiMeters[Index / 2])));
            TestTrue(TEXT("BP text offset uses target direction"), Text->GetComponentLocation().Equals(
                Label->GetActorLocation() + FRotator(0.0, 90.0, 0.0).RotateVector(TextOffsets[Index]), 0.01));
            const FVector TowardCamera = (LabelCamera - Text->GetComponentLocation()).GetSafeNormal2D();
            TestTrue(TEXT("Text faces camera independently of target direction"),
                FVector::DotProduct(TowardCamera, Text->GetForwardVector()) > 0.999);
            TestTrue(TEXT("Text stands upright"), FMath::IsNearlyZero(Text->GetComponentRotation().Pitch)
                && FMath::IsNearlyZero(Text->GetComponentRotation().Roll));
        }
        const FVector MovedCamera(350.0, -500.0, 400.0);
        const FVector PreviousLocation = Effect->DistanceLabels[0].Actor->GetActorLocation();
        const UTextRenderComponent* FirstText =
            Effect->DistanceLabels[0].Actor->FindComponentByClass<UTextRenderComponent>();
        const FVector PreviousTextLocation = FirstText->GetComponentLocation();
        Pawn->SetActorRotation(FRotator(0.0, 180.0, 0.0));
        Effect->UpdateDistanceLabels(Effect->GetFeetLocation(Pawn), FVector(1.0), MovedCamera, true);
        const ATerDodgeRadarLabelActor* FirstLabel = Effect->DistanceLabels[0].Actor.Get();
        TestEqual(TEXT("Camera movement and pawn rotation do not move the ring anchor"),
            FirstLabel->GetActorLocation(), PreviousLocation);
        TestTrue(TEXT("Camera movement does not rotate the text offset around its anchor"),
            FirstText->GetComponentLocation().Equals(PreviousTextLocation, 0.01));
        TestTrue(TEXT("Stationary label follows camera movement"), FVector::DotProduct(
            (MovedCamera - PreviousTextLocation).GetSafeNormal2D(), FirstText->GetForwardVector()) > 0.999);
        DodgeTarget->SetActorLocation(Pawn->GetActorLocation() + FVector(-1200.0, 0.0, 0.0));
        Effect->UpdateDistanceLabels(Effect->GetFeetLocation(Pawn), FVector(1.0), MovedCamera, true);
        TestTrue(TEXT("Moving attacker rotates the ring reference axis"), FVector::Dist2D(
            FirstLabel->GetActorLocation(), Pawn->GetActorLocation() - FVector(300.0, 0.0, 0.0)) < 0.01);
        TestTrue(TEXT("Text offset follows the moving attacker"), FirstText->GetComponentLocation().Equals(
            FirstLabel->GetActorLocation() + FRotator(0.0, 180.0, 0.0).RotateVector(TextOffsets[0]), 0.01));
        ACharacter* NextTarget = Enemies[2];
        NextTarget->SetActorLocation(Pawn->GetActorLocation() + FVector(0.0, -1200.0, 0.0));
        Effect->Play(Pawn, Settings, NextTarget);
        Effect->UpdateDistanceLabels(Effect->GetFeetLocation(Pawn), FVector(1.0), MovedCamera, true);
        TestTrue(TEXT("Next dodge replaces the tracked attacker"), FVector::Dist2D(
            FirstLabel->GetActorLocation(), Pawn->GetActorLocation() - FVector(0.0, 300.0, 0.0)) < 0.01);
        const FVector LastAnchor = FirstLabel->GetActorLocation();
        NextTarget->Destroy();
        Effect->UpdateDistanceLabels(Effect->GetFeetLocation(Pawn), FVector(1.0), MovedCamera, true);
        TestTrue(TEXT("Destroyed attacker preserves the last valid reference axis"),
            FirstLabel->GetActorLocation().Equals(LastAnchor, 0.01));
        Effect->UpdateDistanceLabels(Effect->GetFeetLocation(Pawn), FVector(1.0), MovedCamera, false);
        for (const auto& Label : Effect->DistanceLabels)
        {
            TestTrue(TEXT("Text follows ring blink off"), Label.Actor.IsValid() && Label.Actor->IsHidden());
        }
    }
    Settings.bEnabled = false;
    Effect->Play(Pawn, Settings);
    TestTrue(TEXT("Disabled request stops an active radar"), Effect->IsDisabled());
    TestTrue(TEXT("Idle modifier is disabled"), Effect->IsDisabled());
    TestNull(TEXT("Stop releases target texture"), Effect->TargetTexture.Get());
    TestNull(TEXT("Stop releases MID"), Effect->Material.Get());
    TestTrue(TEXT("Stop releases all distance actors"), Effect->DistanceLabels.IsEmpty());
    TestFalse(TEXT("Stop releases the last dodge target"), Effect->LastDodgeTarget.IsValid());
    Settings.bEnabled = true;
    Effect->Play(Pawn, Settings);
    TestFalse(TEXT("Radar can restart after being disabled"), Effect->IsDisabled());
    TestNotNull(TEXT("Enabled radar recreates material"), Effect->Material.Get());
    TestEqual(TEXT("Enabled radar recreates all labels"), Effect->DistanceLabels.Num(), 6);
    Effect->Stop();
    FlushRenderingCommands();
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
#endif
