#include "Suget/TerSugetFaceLibrary.h"
#include "Misc/AutomationTest.h"
#include "Curves/CurveFloat.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetFaceAnimationTest,
    "Ter.SugetFace.AnimationEvaluation", EAutomationTestFlags::EditorContext
    | EAutomationTestFlags::EngineFilter)

bool FTerSugetFaceAnimationTest::RunTest(const FString& Parameters)
{
    UTerSugetFaceLibrary* Library = NewObject<UTerSugetFaceLibrary>();
    FTerSugetFacePreset Tall;
    Tall.LeftEye.HalfSize.Y = 0.4;
    Tall.RightEye.Rotation = 0.8f;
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
    TestEqual(TEXT("Empty right track preserves base"), Result.RightEye.Rotation, 0.0f);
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
    TestEqual(TEXT("Independent right eye morph"), Result.RightEye.Rotation, 0.4f);
    Animation->LeftKeys[0].Time = 2;
    TestFalse(TEXT("Outside duration fails"), Animation->Evaluate(0, Base, Result));
    Animation->LeftKeys[0].Time = 1;
    UCurveFloat* Transition = NewObject<UCurveFloat>();
    Transition->FloatCurve.AddKey(0, 0);
    Transition->FloatCurve.AddKey(0.5f, 0.1f);
    Transition->FloatCurve.AddKey(1, 1);
    Animation->LeftKeys[1].Blend = ETerSugetFaceBlend::Curve;
    Animation->LeftKeys[1].TransitionCurve = Transition;
    Animation->Evaluate(0.5f, Base, Result);
    TestTrue(TEXT("Custom transition changes pose timing"),
        FMath::IsNearlyEqual(Result.LeftEye.HalfSize.Y, 0.22, 0.00001));
    Animation->LeftKeys[1].TransitionCurve = nullptr;
    Animation->Evaluate(0.5f, Base, Result);
    TestTrue(TEXT("Unassigned custom curve falls back to linear"),
        FMath::IsNearlyEqual(Result.LeftEye.HalfSize.Y, 0.3, 0.00001));
    Animation->LeftKeys[1].TransitionCurve = Transition;
    Animation->LeftCurves.Channels[0].AddKey(0, 0.3f);
    Animation->LeftCurves.Channels[0].AddKey(1, 0.5f);
    Animation->RightCurves.Channels[4].AddKey(0, 0);
    Animation->RightCurves.Channels[4].AddKey(1, 90);
    Animation->Evaluate(0.5f, Base, Result);
    TestTrue(TEXT("Numeric curve overrides left position"),
        FMath::IsNearlyEqual(Result.LeftEye.Center.X, 0.4, 0.00001));
    TestEqual(TEXT("Right rotation curve is independent"), Result.RightEye.Rotation, 45.0f);
    TestTrue(TEXT("Unkeyed size still uses transition curve"),
        FMath::IsNearlyEqual(Result.LeftEye.HalfSize.Y, 0.22, 0.00001));
    TestEqual(TEXT("Animation curves do not mutate source pose"),
        Library->Poses[TEXT("Tall")].LeftEye.HalfSize.Y, 0.4);
    Animation->LeftCurves.Channels[3].AddKey(0, -1);
    Animation->Evaluate(0.5f, Base, Result);
    TestEqual(TEXT("Size cannot collapse below material minimum"),
        Result.LeftEye.HalfSize.Y, 0.0001);
    Library->Poses[TEXT("Tall")].LeftEye.AtlasFrame = 5;
    Transition->FloatCurve.UpdateOrAddKey(0.5f, 2);
    Animation->Evaluate(0.5f, Base, Result);
    TestEqual(TEXT("Transition curve cannot switch atlas frame before pose key"),
        Result.LeftEye.AtlasFrame, Base.LeftEye.AtlasFrame);
    Animation->Evaluate(1, Base, Result);
    TestEqual(TEXT("Atlas changes at exact pose key"), Result.LeftEye.AtlasFrame, 5);
    return true;
}
#endif
