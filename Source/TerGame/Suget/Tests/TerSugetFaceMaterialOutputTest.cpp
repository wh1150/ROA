#include "Suget/TerSugetFaceComponent.h"
#include "Suget/TerSugetFaceLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetFaceMaterialOutputTest,
    "Ter.SugetFace.TEST.MaterialOutput", EAutomationTestFlags::EditorContext
    | EAutomationTestFlags::EngineFilter)

bool FTerSugetFaceMaterialOutputTest::RunTest(const FString& Parameters)
{
    UTerSugetFaceComponent* Face = NewObject<UTerSugetFaceComponent>();
    UMaterial* Material = NewObject<UMaterial>();
    Face->DynamicMaterial = UMaterialInstanceDynamic::Create(Material, Face);
    // 라이브러리 없음: UVAspectRatio/UseVisorUV 2개 + 눈마다 AtlasFrame/Center/HalfSize/Rotation/Color/Emission 6개.
    TestEqual(TEXT("First output initializes every parameter"), Face->WriteEyeParameters(), 14);
    TestEqual(TEXT("Unchanged pose sends nothing"), Face->WriteEyeParameters(), 0);
    TestEqual(TEXT("Eye without library is hidden"),
        Face->DynamicMaterial->K2_GetScalarParameterValue(TEXT("LeftEyeEmission")), 0.0f);

    Face->Gaze[0].Current.X = 0.01;
    TestEqual(TEXT("Left gaze changes only left center"), Face->WriteEyeParameters(), 1);
    TestEqual(TEXT("Material receives composed gaze"),
        Face->DynamicMaterial->K2_GetVectorParameterValue(TEXT("LeftEyeCenter")).R,
        static_cast<float>(Face->AppliedEyes[0].Center.X + 0.01));
    Face->AppliedEyes[1].HalfSize.X += 0.02;
    TestEqual(TEXT("One half size change sends one vector"), Face->WriteEyeParameters(), 1);
    Face->AppliedEyes[0].Color = FLinearColor::Red;
    TestEqual(TEXT("Left color does not resend shape"), Face->WriteEyeParameters(), 1);
    Face->UVAspectRatio = 2;
    TestEqual(TEXT("Aspect change sends one scalar"), Face->WriteEyeParameters(), 1);

    UTerSugetFaceLibrary* Library = NewObject<UTerSugetFaceLibrary>();
    Face->PoseLibrary = Library;
    Face->AppliedEyes[0].AtlasFrame = 7;
    // 라이브러리 변경은 출력 캐시를 비운다: 2 + 아틀라스 구성 5 + 눈 6 x 2.
    TestEqual(TEXT("Atlas initializes every parameter"), Face->WriteEyeParameters(), 19);
    TestEqual(TEXT("Unchanged atlas sends nothing"), Face->WriteEyeParameters(), 0);
    Face->AppliedEyes[1].AtlasFrame = 1;
    TestEqual(TEXT("Atlas frame change sends only that frame"), Face->WriteEyeParameters(), 1);
    Library->AtlasColumns = Library->AtlasRows = 1;
    TestEqual(TEXT("Grid edit refreshes configuration and clamps both frames"),
        Face->WriteEyeParameters(), 7);
    TestEqual(TEXT("Frame is clamped to edited grid"),
        Face->DynamicMaterial->K2_GetScalarParameterValue(TEXT("LeftEyeAtlasFrame")), 0.0f);
    Library->AtlasReferenceHalfSize.X *= 2;
    TestEqual(TEXT("Library edit on same object refreshes configuration"), Face->WriteEyeParameters(), 5);
    TestEqual(TEXT("Configuration is not resent next frame"), Face->WriteEyeParameters(), 0);

    Face->PoseLibrary = NewObject<UTerSugetFaceLibrary>();
    TestEqual(TEXT("Library replacement invalidates output"), Face->WriteEyeParameters(), 19);
    Face->DynamicMaterial = UMaterialInstanceDynamic::Create(Material, Face);
    TestEqual(TEXT("New MID receives every parameter"), Face->WriteEyeParameters(), 19);
    TestEqual(TEXT("New MID then becomes idle"), Face->WriteEyeParameters(), 0);
    return true;
}
#endif
