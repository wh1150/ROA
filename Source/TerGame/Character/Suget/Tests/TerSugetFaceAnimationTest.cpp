#include "Character/Suget/TerSugetFaceLibrary.h"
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
    Library->bUseTextureAtlas = true;
    Library->Poses[TEXT("Tall")].LeftEye.AtlasFrame = 5;
    Transition->FloatCurve.UpdateOrAddKey(0.5f, 2);
    Animation->Evaluate(0.5f, Base, Result);
    TestEqual(TEXT("Transition curve cannot switch atlas frame before pose key"),
        Result.LeftEye.AtlasFrame, Base.LeftEye.AtlasFrame);
    Animation->Evaluate(1, Base, Result);
    TestEqual(TEXT("Atlas changes at exact pose key"), Result.LeftEye.AtlasFrame, 5);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetContourAnimationTest,
    "Ter.SugetFace.ContourAnimation", EAutomationTestFlags::EditorContext
    | EAutomationTestFlags::EngineFilter)

bool FTerSugetContourAnimationTest::RunTest(const FString& Parameters)
{
    UTerSugetEyeContour* Default = NewObject<UTerSugetEyeContour>();
    FTerSugetFacePreset Open;
    Open.LeftEye.ContourPoints = Default->Points;
    Open.RightEye.ContourPoints = Default->Points;
    FTerSugetFacePreset Closed = Open;
    for (FTerSugetContourPoint& Point : Closed.LeftEye.ContourPoints)
    {
        Point.Position.Y = 0.75 + (Point.Position.Y - 0.5) * 0.08;
        Point.Incoming.Y *= 0.08;
        Point.Outgoing.Y *= 0.08;
    }
    Closed.RightEye.ContourPoints = Closed.LeftEye.ContourPoints;
    UTerSugetFaceLibrary* Library = NewObject<UTerSugetFaceLibrary>();
    Library->Poses.Add(TEXT("Open"), Open);
    Library->Poses.Add(TEXT("Closed"), Closed);
    UTerSugetFaceAnimation* Animation = NewObject<UTerSugetFaceAnimation>();
    Animation->Library = Library;
    Animation->Duration = 1;
    FTerSugetFaceKey A;
    A.PoseName = TEXT("Open");
    A.Blend = ETerSugetFaceBlend::Linear;
    FTerSugetFaceKey B;
    B.Time = 1;
    B.PoseName = TEXT("Closed");
    Animation->LeftKeys = {B, A};
    FTerSugetFacePreset Result;
    TestTrue(TEXT("Contour keys evaluate"), Animation->Evaluate(0.5, Open, Result));
    TestEqual(TEXT("Eight matching points retained"), Result.LeftEye.ContourPoints.Num(), 8);
    TestTrue(TEXT("Positions interpolate"), Result.LeftEye.ContourPoints[2].Position.Equals(
        (Open.LeftEye.ContourPoints[2].Position + Closed.LeftEye.ContourPoints[2].Position) / 2));
    TestTrue(TEXT("Handles interpolate"), Result.LeftEye.ContourPoints[2].Outgoing.Equals(
        (Open.LeftEye.ContourPoints[2].Outgoing + Closed.LeftEye.ContourPoints[2].Outgoing) / 2));
    TestTrue(TEXT("Empty right track preserves base"), Result.RightEye.ContourPoints[0]
        .Position.Equals(Open.RightEye.ContourPoints[0].Position));
    Animation->LeftKeys[1].Blend = ETerSugetFaceBlend::Hold;
    Animation->Evaluate(0.9f, Open, Result);
    TestTrue(TEXT("Hold retains contour"), Result.LeftEye.ContourPoints[0].Position.Equals(
        Open.LeftEye.ContourPoints[0].Position));
    Animation->Evaluate(1, Open, Result);
    TestTrue(TEXT("Endpoint reaches closed"), Result.LeftEye.ContourPoints[0].Position.Equals(
        Closed.LeftEye.ContourPoints[0].Position));
    B.Time = 0.5;
    Animation->RightKeys = {A, B};
    Animation->Evaluate(0.75, Open, Result);
    TestTrue(TEXT("Independent right eye timing"), Result.RightEye.ContourPoints[0]
        .Position.Equals(Closed.RightEye.ContourPoints[0].Position));
    Library->Poses[TEXT("Closed")].LeftEye.ContourPoints.Pop();
    TestFalse(TEXT("Invalid topology fails evaluation"), Animation->Evaluate(1, Open, Result));
    TestEqual(TEXT("Failure restores both base eyes"), Result.LeftEye.ContourPoints.Num(), 8);
    Library->Poses[TEXT("Closed")] = Closed;
    Library->Poses.Add(TEXT("MissingPoints"), FTerSugetFacePreset());
    Library->Poses[TEXT("MissingPoints")].LeftEye.ContourPoints.Empty();
    Animation->LeftKeys[1].Blend = ETerSugetFaceBlend::Linear;
    Animation->LeftKeys[0].PoseName = TEXT("MissingPoints");
    TestFalse(TEXT("Missing contour points are refused"),
        Animation->Evaluate(0.5, Open, Result));
    return true;
}
#endif
