#include "Character/Suget/TerSugetFaceLibrary.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetFaceAnimationTest,
    "Ter.SugetFace.AnimationEvaluation", EAutomationTestFlags::EditorContext
    | EAutomationTestFlags::EngineFilter)

bool FTerSugetFaceAnimationTest::RunTest(const FString& Parameters)
{
    UTerSugetFaceLibrary* Library = NewObject<UTerSugetFaceLibrary>();
    FTerSugetFacePreset Tall;
    Tall.LeftEye.HalfSize.Y = 0.4;
    Tall.RightEye.TopTaper = 0.8f;
    Library->Poses.Add(TEXT("Tall"), Tall);
    UTerSugetFaceAnimation* Animation = NewObject<UTerSugetFaceAnimation>();
    Animation->Library = Library;
    Animation->Duration = 1.0f;
    FTerSugetFaceKey End;
    End.Time = 1;
    End.PoseName = TEXT("Tall");
    FTerSugetFaceKey Start;
    Start.Blend = ETerSugetFaceBlend::Linear;
    Animation->LeftKeys = {End, Start};
    FTerSugetFacePreset Base;
    Base.LeftEye.HalfSize.Y = 0.2;
    FTerSugetFacePreset Result;
    TestTrue(TEXT("Unsorted tracks evaluate"), Animation->Evaluate(0.5f, Base, Result));
    TestEqual(TEXT("Linear halfway height"), Result.LeftEye.HalfSize.Y, 0.3);
    TestEqual(TEXT("Empty right track preserves base"), Result.RightEye.TopTaper, 0.0f);
    Animation->LeftKeys[1].Blend = ETerSugetFaceBlend::Hold;
    Animation->Evaluate(0.5f, Base, Result);
    TestEqual(TEXT("Hold preserves starting pose"), Result.LeftEye.HalfSize.Y, 0.2);
    Animation->Evaluate(1.0f, Base, Result);
    TestEqual(TEXT("Endpoint reaches target"), Result.LeftEye.HalfSize.Y, 0.4);
    Animation->LeftKeys[0].PoseName = TEXT("Missing");
    TestFalse(TEXT("Missing pose fails"), Animation->Evaluate(0, Base, Result));
    TestEqual(TEXT("Failure restores complete base"), Result.LeftEye.HalfSize.Y, 0.2);
    Animation->LeftKeys[0].PoseName = TEXT("Tall");
    Animation->RightKeys = Animation->LeftKeys;
    Animation->RightKeys[1].Blend = ETerSugetFaceBlend::Smooth;
    Animation->Evaluate(0.5f, Base, Result);
    TestEqual(TEXT("Independent right eye morph"), Result.RightEye.TopTaper, 0.4f);
    Animation->LeftKeys[0].Time = 2;
    TestFalse(TEXT("Outside duration fails"), Animation->Evaluate(0, Base, Result));
    return true;
}
#endif
