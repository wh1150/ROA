#include "Camera/Modifier/TerCameraModifier_DodgeWorldScan.h"

#include "Camera/PlayerCameraManager.h"
#include "Boss/Projectile/TerBossMissileActor.h"
#include "Boss/Projectile/TerMissileImpactIndicator.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Player/Component/TerLockOnTarget.h"
#include "Suget/TerSuget.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDodgeWorldScanRuntimeTest, "Ter.Camera.DodgeWorldScan.Runtime",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDodgeWorldScanRuntimeTest::RunTest(const FString& Parameters)
{
    UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Ter/VFX/Movement/JustDodgeWorldScan/Materials/"
            "MI_TerDodgeWorldScanPP.MI_TerDodgeWorldScanPP"));
    if (!TestNotNull(TEXT("World scan material exists"), Parent))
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
    auto* Effect = Cast<UTerCameraModifier_DodgeWorldScan>(
        Camera->AddNewCameraModifier(UTerCameraModifier_DodgeWorldScan::StaticClass()));
    // 장비는 플레이어에 부착된 별도 Actor다. 기존 스텐실을 되돌리는지 검증한다.
    AActor* Weapon = World->SpawnActor<AActor>();
    UStaticMeshComponent* WeaponMesh = NewObject<UStaticMeshComponent>(Weapon);
    Weapon->SetRootComponent(WeaponMesh);
    WeaponMesh->SetStaticMesh(
        LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    WeaponMesh->RegisterComponent();
    Weapon->AttachToActor(Pawn, FAttachmentTransformRules::KeepRelativeTransform);
    WeaponMesh->SetRenderCustomDepth(true);
    WeaponMesh->SetCustomDepthStencilValue(27);
    // 스겟은 주인과 별도 Pawn이어도 제외한다.
    ATerSuget* Suget = World->SpawnActor<ATerSuget>();
    const bool bPreviousPlayerDepth = Pawn->GetMesh()->bRenderCustomDepth;
    const int32 PreviousPlayerStencil = Pawn->GetMesh()->CustomDepthStencilValue;
    // Actor 태그와 특정 Component 태그를 일반 Actor에서도 지원해야 한다.
    AActor* TaggedActor = World->SpawnActor<AActor>();
    TaggedActor->Tags.Add(TEXT("DodgeWorldScan.Exclude"));
    UStaticMeshComponent* TaggedActorMesh = NewObject<UStaticMeshComponent>(TaggedActor);
    TaggedActor->SetRootComponent(TaggedActorMesh);
    TaggedActorMesh->SetStaticMesh(WeaponMesh->GetStaticMesh());
    TaggedActorMesh->RegisterComponent();
    AActor* PartialActor = World->SpawnActor<AActor>();
    UStaticMeshComponent* UntaggedMesh = NewObject<UStaticMeshComponent>(PartialActor);
    PartialActor->SetRootComponent(UntaggedMesh);
    UntaggedMesh->SetStaticMesh(WeaponMesh->GetStaticMesh());
    UntaggedMesh->RegisterComponent();
    UStaticMeshComponent* TaggedMesh = NewObject<UStaticMeshComponent>(PartialActor);
    TaggedMesh->SetupAttachment(UntaggedMesh);
    TaggedMesh->SetStaticMesh(WeaponMesh->GetStaticMesh());
    TaggedMesh->ComponentTags.Add(TEXT("DodgeWorldScan.Exclude"));
    TaggedMesh->RegisterComponent();
    UClass* MissileClass = LoadClass<ABossMissileActor>(nullptr,
        TEXT("/Game/Ter/Boss/Crunch/Projectile/BP_Crunch_Missile.BP_Crunch_Missile_C"));
    ABossMissileActor* Missile = nullptr;
    UStaticMeshComponent* MissileGround = nullptr;
    if (TestNotNull(TEXT("Missile Blueprint exists"), MissileClass))
    {
        Missile = World->SpawnActor<ABossMissileActor>(MissileClass);
        const FVector GroundNormal(0.0, 0.6, 0.8);
        TestTrue(TEXT("Missile launches"), Missile->Launch(FVector(100.0, 200.0, 0.0), GroundNormal));
        if (TestNotNull(TEXT("BP indicator actor is resolved"), Missile->IndicatorActor.Get()))
        {
            TInlineComponentArray<UStaticMeshComponent*, 8> Parts(Missile->IndicatorActor.Get());
            for (UStaticMeshComponent* Part : Parts)
            {
                if (Part->ComponentHasTag(TEXT("MissileIndicator.Grid"))) { MissileGround = Part; }
            }
            TestNotNull(TEXT("Ground grid mesh exists"), MissileGround);
            const FVector IndicatorLocation = Missile->IndicatorActor->GetActorLocation();
            TestTrue(TEXT("Indicator follows ground normal"), FVector::DotProduct(
                MissileGround->GetUpVector(), GroundNormal) > 0.999);
            const double HalfWidth = Missile->IndicatorActor->ReferenceRadius
                * Missile->IndicatorActor->GetActorScale3D().X;
            TestTrue(TEXT("Indicator keeps explosion radius"),
                FMath::IsNearlyEqual(HalfWidth, double(Missile->ExplosionRadius), 0.01));
            Missile->SetActorLocation(FVector(500.0, 500.0, 500.0));
            TestTrue(TEXT("Indicator does not follow flying missile"),
                Missile->IndicatorActor->GetActorLocation().Equals(IndicatorLocation, 0.01));
        }
    }
    FTerDodgeWorldScanSettings Settings;
    Settings.Material = Parent;
    Settings.bEnabled = false;
    Effect->Play(Pawn, Settings);
    TestTrue(TEXT("Disabled effect is idle"), Effect->IsDisabled());
    TestNull(TEXT("Disabled effect allocates no MID"), Effect->Material.Get());
    Settings.bEnabled = true;
    Pawn->SetActorLocation(FVector(300.0, 200.0, 100.0));
    Effect->Play(Pawn, Settings);
    TestNotNull(TEXT("Enabled effect creates MID"), Effect->Material.Get());
    const int32 OwnedStencil = Effect->MaskStencil;
    TestTrue(TEXT("Mask uses a nonzero independent stencil"),
        OwnedStencil > 0 && OwnedStencil != 27);
    TestEqual(TEXT("Player is masked"), Pawn->GetMesh()->CustomDepthStencilValue, OwnedStencil);
    TestEqual(TEXT("Attached weapon is masked"), WeaponMesh->CustomDepthStencilValue, OwnedStencil);
    TestEqual(TEXT("Suget is masked"),
        Suget->GetSugetMesh()->CustomDepthStencilValue, OwnedStencil);
    TestEqual(TEXT("Actor tag masks a general actor"),
        TaggedActorMesh->CustomDepthStencilValue, OwnedStencil);
    TestEqual(TEXT("Component tag masks only selected mesh"),
        TaggedMesh->CustomDepthStencilValue, OwnedStencil);
    TestFalse(TEXT("Sibling without tag stays unchanged"), UntaggedMesh->bRenderCustomDepth != 0);
    if (Missile && MissileGround)
    {
        TestEqual(TEXT("Preexisting missile indicator is excluded"),
            MissileGround->CustomDepthStencilValue, OwnedStencil);
        TInlineComponentArray<UTextRenderComponent*, 2> Texts(Missile->IndicatorActor.Get());
        for (UTextRenderComponent* Text : Texts)
        {
            TestEqual(TEXT("Warning text is also excluded"), Text->CustomDepthStencilValue, OwnedStencil);
        }
        Missile->Destroy();
    }
    const FLinearColor Origin =
        Effect->Material->K2_GetVectorParameterValue(TEXT("WaveOriginWorld"));
    UMaterialInstanceDynamic* PreviousMaterial = Effect->Material.Get();
    FMinimalViewInfo View;
    Pawn->SetActorLocation(FVector(800.0, 900.0, 100.0));
    Effect->ModifyCamera(0.0f, View);
    TestEqual(TEXT("Origin stays at activation position"),
        Effect->Material->K2_GetVectorParameterValue(TEXT("WaveOriginWorld")), Origin);
    AActor* NewTaggedActor = World->SpawnActor<AActor>();
    UStaticMeshComponent* NewTaggedMesh = NewObject<UStaticMeshComponent>(NewTaggedActor);
    NewTaggedActor->SetRootComponent(NewTaggedMesh);
    NewTaggedMesh->SetStaticMesh(WeaponMesh->GetStaticMesh());
    NewTaggedMesh->ComponentTags.Add(TEXT("DodgeWorldScan.Exclude"));
    NewTaggedMesh->RegisterComponent();
    Effect->ModifyCamera(0.0f, View);
    TestEqual(TEXT("Spawned component-tagged actor is excluded"),
        NewTaggedMesh->CustomDepthStencilValue, OwnedStencil);
    // 효과 도중 태어난 실제 적 BP도 다음 갱신에서 마스킹한다.
    UClass* BossClass = LoadClass<APawn>(nullptr,
        TEXT("/Game/Ter/Boss/Crunch/BP_BossCrunch.BP_BossCrunch_C"));
    if (TestNotNull(TEXT("Actual enemy Blueprint exists"), BossClass))
    {
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        APawn* Boss = World->SpawnActor<APawn>(BossClass, FVector(1200.0, 0.0, 100.0),
            FRotator::ZeroRotator, Spawn);
        TestTrue(TEXT("Enemy is identified without acquisition filtering"),
            Boss->Implements<UTerLockOnTarget>());
        Effect->ModifyCamera(0.0f, View);
        const ACharacter* BossCharacter = Cast<ACharacter>(Boss);
        TestEqual(TEXT("New enemy mesh is masked"),
            BossCharacter->GetMesh()->CustomDepthStencilValue, OwnedStencil);
        Boss->Destroy();
    }
    Effect->Play(Pawn, Settings);
    TestEqual(TEXT("Retrigger reuses MID"), Effect->Material.Get(), PreviousMaterial);
    TestEqual(TEXT("Retrigger starts at new character location"),
        Effect->Material->K2_GetVectorParameterValue(TEXT("WaveOriginWorld")),
        FLinearColor(Pawn->GetActorLocation()));
    // 다른 효과가 나중에 바꾼 값은 복원 과정에서 덮어쓰지 않는다.
    Suget->GetSugetMesh()->SetCustomDepthStencilValue(42);
    Effect->Stop();
    TestEqual(TEXT("Previous player depth flag is restored"),
        Pawn->GetMesh()->bRenderCustomDepth, bPreviousPlayerDepth);
    TestEqual(TEXT("Previous player stencil is restored"),
        Pawn->GetMesh()->CustomDepthStencilValue, PreviousPlayerStencil);
    TestEqual(TEXT("Weapon stencil is restored"), WeaponMesh->CustomDepthStencilValue, 27);
    TestTrue(TEXT("Weapon depth flag is restored"), WeaponMesh->bRenderCustomDepth);
    TestFalse(TEXT("Tagged actor depth flag is restored"), TaggedActorMesh->bRenderCustomDepth != 0);
    TestFalse(TEXT("Tagged component depth flag is restored"), TaggedMesh->bRenderCustomDepth != 0);
    TestEqual(TEXT("New mask owner is preserved"),
        Suget->GetSugetMesh()->CustomDepthStencilValue, 42);
    TestTrue(TEXT("Spawn listener is released"), !Effect->SpawnHandle.IsValid());
    TestNull(TEXT("MID is released"), Effect->Material.Get());
    TestTrue(TEXT("Idle effect is disabled"), Effect->IsDisabled());
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
#endif
