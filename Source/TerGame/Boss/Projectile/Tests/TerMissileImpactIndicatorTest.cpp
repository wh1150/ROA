#include "Boss/Projectile/TerMissileImpactIndicator.h"

#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerMissileImpactIndicatorTest, "Ter.Boss.MissileIndicator.Timeline",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMissileImpactIndicatorTest::RunTest(const FString& Parameters)
{
    UClass* Class = LoadClass<ATerMissileImpactIndicator>(nullptr,
        TEXT("/Game/Ter/Boss/Crunch/Projectile/Indicator/"
            "BP_MissileImpactIndicator.BP_MissileImpactIndicator_C"));
    if (!TestNotNull(TEXT("Composed indicator Blueprint exists"), Class))
    {
        return false;
    }
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    auto* Actor = World->SpawnActor<ATerMissileImpactIndicator>(Class);
    Actor->RotationSpeed = 90.0f;
    const FVector Normal(0.0, 0.6, 0.8);
    Actor->Initialize(Actor->ReferenceRadius, Normal);
    TInlineComponentArray<UStaticMeshComponent*, 8> Meshes(Actor);
    UStaticMeshComponent* Ground = nullptr;
    UStaticMeshComponent* Air = nullptr;
    for (UStaticMeshComponent* Mesh : Meshes)
    {
        if (Mesh->ComponentHasTag(TEXT("MissileIndicator.Grid")))
        {
            Ground = Mesh;
        }
        else
        {
            Air = Mesh;
            TestFalse(TEXT("Late elements are hidden initially"), Mesh->IsVisible());
        }
    }
    if (TestNotNull(TEXT("Ground grid component exists"), Ground)
        && TestNotNull(TEXT("Air component exists"), Air))
    {
        TestTrue(TEXT("Ground is visible immediately"), Ground->IsVisible());
        TestTrue(TEXT("Ground follows terrain normal"), FVector::DotProduct(Ground->GetUpVector(), Normal) > 0.999);
        TestTrue(TEXT("Air stays upright"), FVector::DotProduct(Air->GetUpVector(), FVector::UpVector) > 0.999);
        const FTransform Transform = Ground->GetComponentTransform();
        UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Ground->GetMaterial(0));
        const float Cells = Material->K2_GetScalarParameterValue(TEXT("GridCells"));
        const float Arm = Material->K2_GetScalarParameterValue(TEXT("GridArm"));
        TestEqual(TEXT("Grid intensity starts faint"),
            Material->K2_GetScalarParameterValue(TEXT("GridProgress")), 0.0f);
        Actor->SetFlightProgress(0.95f);
        TestTrue(TEXT("Grid geometry remains fixed"), Ground->GetComponentTransform().Equals(Transform));
        TestEqual(TEXT("Grid cell count remains fixed"), Material->K2_GetScalarParameterValue(TEXT("GridCells")), Cells);
        TestEqual(TEXT("Grid arms remain fixed"), Material->K2_GetScalarParameterValue(TEXT("GridArm")), Arm);
        TestEqual(TEXT("Only grid intensity progresses"),
            Material->K2_GetScalarParameterValue(TEXT("GridProgress")), 0.95f);
        for (UStaticMeshComponent* Mesh : Meshes)
        {
            TestTrue(TEXT("All meshes reveal near impact"), Mesh->IsVisible());
        }
        TArray<FRotator> BeforeRotations;
        for (UStaticMeshComponent* Mesh : Meshes)
        {
            BeforeRotations.Add(Mesh->GetComponentRotation());
        }
        Actor->Tick(0.5f);
        int32 RotatingCount = 0;
        UStaticMeshComponent* RotatingMesh = nullptr;
        for (int32 Index = 0; Index < Meshes.Num(); ++Index)
        {
            UStaticMeshComponent* Mesh = Meshes[Index];
            const bool bRotating = Mesh->ComponentHasTag(TEXT("MissileIndicator.Rotate"));
            const FRotator Expected = BeforeRotations[Index]
                + FRotator(0.0f, bRotating ? 45.0f : 0.0f, 0.0f);
            TestTrue(TEXT("Only tagged air rings and band rotate"),
                Mesh->GetComponentRotation().Equals(Expected, 0.01f));
            RotatingCount += bRotating ? 1 : 0;
            if (bRotating)
            {
                RotatingMesh = Mesh;
            }
        }
        TestEqual(TEXT("Two air rings and warning band rotate"), RotatingCount, 3);
        TestTrue(TEXT("Ground stays fixed during rotation"), Ground->GetComponentTransform().Equals(Transform));
        if (TestNotNull(TEXT("Rotating mesh exists"), RotatingMesh))
        {
            Actor->RotationSpeed = 0.0f;
            const FRotator AirRotation = RotatingMesh->GetComponentRotation();
            Actor->Tick(0.5f);
            TestTrue(TEXT("Zero speed stops rotation"), RotatingMesh->GetComponentRotation().Equals(AirRotation));
            Actor->RotationSpeed = -90.0f;
            Actor->Tick(0.0f);
            TestTrue(TEXT("Paused world delta preserves rotation"),
                RotatingMesh->GetComponentRotation().Equals(AirRotation));
            Actor->Tick(0.5f);
            TestTrue(TEXT("Negative speed reverses rotation"),
                RotatingMesh->GetComponentRotation().Equals(AirRotation - FRotator(0.0f, 45.0f, 0.0f), 0.01f));
        }
    }
    TInlineComponentArray<UTextRenderComponent*, 2> Texts(Actor);
    TestEqual(TEXT("Warning has two authored text lines"), Texts.Num(), 2);
    for (UTextRenderComponent* Text : Texts)
    {
        TestTrue(TEXT("Warning text is visible near impact"), Text->IsVisible());
    }
    Actor->BlinkCount = 3;
    Actor->BlinkDuration = 0.45f;
    Actor->BeginImpact();
    Actor->Tick(Actor->BlinkDuration * 0.75f / 3.0f);
    TestTrue(TEXT("Impact uses common blink off phase"), Actor->IsHidden());
    Actor->Tick(Actor->BlinkDuration * 0.5f / 3.0f);
    TestFalse(TEXT("Impact blinks back on"), Actor->IsHidden());
    Actor->Tick(Actor->BlinkDuration);
    TestTrue(TEXT("Indicator is removed after blinking"), Actor->IsActorBeingDestroyed());
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
#endif
