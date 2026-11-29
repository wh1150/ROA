#include "Suget/TerSugetFaceComponent.h"
#include "Suget/TerSugetFaceLibrary.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetFaceParameterTest, "Ter.SugetFace.ParameterUpdates",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSugetFaceParameterTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AActor* Actor = World->SpawnActor<AActor>();
    UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Actor);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Actor->AddInstanceComponent(Mesh);
    Actor->SetRootComponent(Mesh);
    Mesh->RegisterComponent();
    UTerSugetFaceComponent* Face = NewObject<UTerSugetFaceComponent>(Actor);
    Actor->AddInstanceComponent(Face);
    Face->FaceMesh = Mesh;
    Face->MaterialSlot = Mesh->GetMaterialSlotNames()[0];
    // Parameter storage can be checked without compiling or depending on a project shader.
    UTerSugetFaceLibrary* Library = NewObject<UTerSugetFaceLibrary>(Face);
    Library->AtlasMaterial = NewObject<UMaterial>(Face);
    Face->PoseLibrary = Library;
    Face->bAutoBlinkEnabled = false;
    Face->RegisterComponent();
    if (!TestTrue(TEXT("Initial MID created"), Face->InitializeFace()))
    {
        World->GetOutermost()->SetDirtyFlag(false);
        World->DestroyWorld(false);
        return false;
    }
    UMaterialInstanceDynamic* Material = Face->GetFaceMaterial();
    FTerSugetEyeSettings Eye = Face->LeftEye;
    const FLinearColor RightCenter = Material->K2_GetVectorParameterValue(TEXT("RightEyeCenter"));
    Eye.Center.X += 0.02;
    Face->SetEyeSettings(ETerSugetFaceEye::Left, Eye, false);
    TestEqual(TEXT("Left center reaches MID"),
        Material->K2_GetVectorParameterValue(TEXT("LeftEyeCenter")).R, float(Eye.Center.X));
    TestEqual(TEXT("Right center remains independent"),
        Material->K2_GetVectorParameterValue(TEXT("RightEyeCenter")), RightCenter);
    Eye.HalfSize = FVector2D(-1, 0);
    Face->SetEyeSettings(ETerSugetFaceEye::Left, Eye, false);
    TestEqual(TEXT("Half size is clamped before caching"),
        Material->K2_GetVectorParameterValue(TEXT("LeftEyeHalfSize")), FLinearColor(0.0001f, 0.0001f, 0, 0));
    TestEqual(TEXT("Authored emission reaches MID"),
        Material->K2_GetScalarParameterValue(TEXT("LeftEyeEmission")), Eye.Emission);

    // 같은 MID에서 라이브러리 격자 편집이 반영되는지 확인한다.
    Library->AtlasColumns = Library->AtlasRows = 2;
    Eye.AtlasFrame = 99;
    Face->SetEyeSettings(ETerSugetFaceEye::Left, Eye, false);
    TestEqual(TEXT("Atlas frame respects current grid"),
        Material->K2_GetScalarParameterValue(TEXT("LeftEyeAtlasFrame")), 3.0f);
    TestEqual(TEXT("Atlas eye keeps authored emission"),
        Material->K2_GetScalarParameterValue(TEXT("LeftEyeEmission")), Eye.Emission);
    TestEqual(TEXT("Missing atlas is hidden"),
        Material->K2_GetScalarParameterValue(TEXT("AtlasVisible")), 0.0f);
    Library->AtlasTexture = NewObject<UTexture2D>(Face);
    Face->SetEyeSettings(ETerSugetFaceEye::Left, Eye, false);
    TestTrue(TEXT("Same library texture change reaches MID"),
        Material->K2_GetTextureParameterValue(TEXT("FaceAtlas")) == Library->AtlasTexture.Get());
    TestEqual(TEXT("Texture assignment restores atlas visibility"),
        Material->K2_GetScalarParameterValue(TEXT("AtlasVisible")), 1.0f);
    Library->AtlasColumns = 3;
    Library->AtlasReferenceHalfSize = FVector2D(0.2, 0.3);
    Face->SetEyeSettings(ETerSugetFaceEye::Left, Eye, false);
    TestEqual(TEXT("Same library edits update grid"),
        Material->K2_GetVectorParameterValue(TEXT("AtlasGrid")), FLinearColor(3, 2, 0, 0));
    TestEqual(TEXT("Grid change reclamps cached frame"),
        Material->K2_GetScalarParameterValue(TEXT("LeftEyeAtlasFrame")), 5.0f);
    TestEqual(TEXT("Same library edits update reference size"),
        Material->K2_GetVectorParameterValue(TEXT("AtlasReferenceHalfSize")), FLinearColor(0.2f, 0.3f, 0, 0));

    Eye.Emission = 0;
    Face->SetEyeSettings(ETerSugetFaceEye::Left, Eye, false);
    Library->AtlasMaterial = NewObject<UMaterial>(Face);
    TestTrue(TEXT("Replacement MID initialized"), Face->InitializeFace());
    UMaterialInstanceDynamic* Replacement = Face->GetFaceMaterial();
    TestNotEqual(TEXT("Replacement has distinct identity"), Replacement, Material);
    if (Replacement)
    {
        TestEqual(TEXT("Unchanged center is sent to replacement MID"),
            Replacement->K2_GetVectorParameterValue(TEXT("LeftEyeCenter")).R, float(Eye.Center.X));
        TestEqual(TEXT("Initial zero is also written to replacement MID"),
            Replacement->K2_GetScalarParameterValue(TEXT("LeftEyeEmission")), 0.0f);
        TestTrue(TEXT("Zero emission has an explicit override, not just a default lookup"),
            Replacement->ScalarParameterValues.ContainsByPredicate([](const FScalarParameterValue& Value)
                { return Value.ParameterInfo.Name == TEXT("LeftEyeEmission"); }));
    }
    World->GetOutermost()->SetDirtyFlag(false);
    World->DestroyWorld(false);
    return true;
}
#endif
