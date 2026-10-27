#include "Camera/Modifier/TerCameraModifier_ShieldTransition.h"

#include "Curves/CurveFloat.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerShieldTransitionCurveTest, "Ter.Camera.ShieldTransition.Curve",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerShieldTransitionCurveTest::RunTest(const FString& Parameters)
{
    UTerCameraModifier_ShieldTransition* Effect = NewObject<UTerCameraModifier_ShieldTransition>();
    Effect->StartTime = 10.0f;
    Effect->TransitionDuration = 2.0f;
    Effect->StartProgress = 1.0f;
    Effect->TargetProgress = 0.0f;
    TestEqual(TEXT("No curve preserves linear break"), Effect->EvaluateProgress(11.0f), 0.5f);

    UCurveFloat* Curve = NewObject<UCurveFloat>();
    Curve->FloatCurve.AddKey(0.0f, 0.0f);
    Curve->FloatCurve.AddKey(0.5f, 0.25f);
    Curve->FloatCurve.AddKey(1.0f, 1.0f);
    Effect->ProgressCurve = Curve;
    TestEqual(TEXT("Break uses normalized curve time"), Effect->EvaluateProgress(11.0f), 0.75f);
    TestEqual(TEXT("Paused time preserves progress"), Effect->EvaluateProgress(11.0f), 0.75f);
    TestEqual(TEXT("Break reaches target before fade"), Effect->EvaluateProgress(12.0f), 0.0f);
    TestEqual(TEXT("Fade holds final progress"), Effect->EvaluateProgress(13.0f), 0.0f);

    // 중단 시 커브가 만든 현재 위치를 다음 방향의 시작점으로 넘긴다.
    Effect->StartProgress = Effect->EvaluateProgress(11.0f);
    Effect->TargetProgress = 1.0f;
    Effect->StartTime = 11.0f;
    Effect->ProgressCurve = nullptr;
    TestEqual(TEXT("Reverse begins at curved output"), Effect->EvaluateProgress(11.0f), 0.75f);
    TestEqual(TEXT("Restore remains linear"), Effect->EvaluateProgress(12.0f), 0.875f);

    UCurveFloat* RestoreCurve = NewObject<UCurveFloat>();
    RestoreCurve->FloatCurve.AddKey(0.0f, 0.0f);
    RestoreCurve->FloatCurve.AddKey(0.5f, 0.75f);
    RestoreCurve->FloatCurve.AddKey(1.0f, 1.0f);
    Effect->ProgressCurve = RestoreCurve;
    TestEqual(TEXT("Restore uses its independent curve"), Effect->EvaluateProgress(12.0f), 0.9375f);
    TestEqual(TEXT("Restore curve reaches target"), Effect->EvaluateProgress(13.0f), 1.0f);
    Effect->StartTime = 10.0f;
    Effect->StartProgress = 1.0f;
    Effect->TargetProgress = 0.0f;
    Effect->ProgressCurve = Curve;
    TestEqual(TEXT("Break curve remains independent"), Effect->EvaluateProgress(11.0f), 0.75f);
    return true;
}
#endif
