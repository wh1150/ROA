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
    TestEqual(TEXT("First contour output initializes every parameter"), Face->WriteEyeParameters(), 43);
    TestEqual(TEXT("Unchanged pose sends nothing"), Face->WriteEyeParameters(), 0);

    Face->Gaze[0].Current.X = 0.01;
    TestEqual(TEXT("Left gaze changes only left center"), Face->WriteEyeParameters(), 1);
    TestEqual(TEXT("Material receives composed gaze"),
        Face->DynamicMaterial->K2_GetVectorParameterValue(TEXT("LeftEyeCenter")).R,
        static_cast<float>(Face->AppliedEyes[0].Center.X + 0.01));
    Face->AppliedEyes[1].ContourPoints[3].Outgoing.X += 0.02;
    TestEqual(TEXT("One contour handle sends one vector"), Face->WriteEyeParameters(), 1);
    Face->AppliedEyes[0].Color = FLinearColor::Red;
    TestEqual(TEXT("Left color does not resend shape"), Face->WriteEyeParameters(), 1);
    Face->UVAspectRatio = 2;
    TestEqual(TEXT("Aspect change sends one scalar"), Face->WriteEyeParameters(), 1);

    const TArray<FTerSugetContourPoint> ValidPoints = Face->AppliedEyes[0].ContourPoints;
    Face->AppliedEyes[0].ContourPoints.Reset();
    TestEqual(TEXT("Invalid contour only disables emission"), Face->WriteEyeParameters(), 1);
    TestEqual(TEXT("Invalid contour is hidden"),
        Face->DynamicMaterial->K2_GetScalarParameterValue(TEXT("LeftEyeEmission")), 0.0f);
    Face->AppliedEyes[0].ContourPoints = ValidPoints;
    TestEqual(TEXT("Valid contour restores emission"), Face->WriteEyeParameters(), 1);

    UTerSugetFaceLibrary* Library = NewObject<UTerSugetFaceLibrary>();
    Library->bUseTextureAtlas = true;
    Face->PoseLibrary = Library;
    Face->AppliedEyes[0].AtlasFrame = 7;
    TestEqual(TEXT("Atlas initializes without contour parameters"), Face->WriteEyeParameters(), 18);
    TestEqual(TEXT("Unchanged atlas sends nothing"), Face->WriteEyeParameters(), 0);
    Face->AppliedEyes[0].ContourPoints[0].Position.X += 0.1;
    TestEqual(TEXT("Atlas ignores unused contour changes"), Face->WriteEyeParameters(), 0);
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

    Library->bUseTextureAtlas = false;
    TestEqual(TEXT("Mode change restores all contour output"), Face->WriteEyeParameters(), 43);
    Face->PoseLibrary = NewObject<UTerSugetFaceLibrary>();
    TestEqual(TEXT("Library replacement invalidates output"), Face->WriteEyeParameters(), 43);
    Face->DynamicMaterial = UMaterialInstanceDynamic::Create(Material, Face);
    TestEqual(TEXT("New MID receives every contour parameter"), Face->WriteEyeParameters(), 43);
    TestEqual(TEXT("New MID then becomes idle"), Face->WriteEyeParameters(), 0);
    return true;
}
#endif
