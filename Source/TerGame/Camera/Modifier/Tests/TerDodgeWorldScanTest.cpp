#include "Camera/ScreenEffect/TerDodgeWorldScanSettings.h"

#include "Curves/CurveFloat.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDodgeWorldScanTest, "Ter.Camera.DodgeWorldScan.Timing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDodgeWorldScanTest::RunTest(const FString& Parameters)
{
    FTerDodgeWorldScanSettings Settings;
    Settings.ExpandDuration = 0.4f;
    Settings.HoldDuration = 0.2f;
    Settings.FadeOutDuration = 0.4f;
    TestEqual(TEXT("Wave starts at zero"), Settings.GetProgress(0.0f), 0.0f);
    TestTrue(TEXT("Wave expands smoothly"),
        FMath::IsNearlyEqual(Settings.GetProgress(0.2f), 0.5f, UE_KINDA_SMALL_NUMBER));
    TestEqual(TEXT("Wave stays expanded"), Settings.GetProgress(0.7f), 1.0f);
    TestEqual(TEXT("Hold stays opaque"), Settings.GetOpacity(0.5f), 1.0f);
    TestTrue(TEXT("Whole effect fades"),
        FMath::IsNearlyEqual(Settings.GetOpacity(0.8f), 0.5f, UE_KINDA_SMALL_NUMBER));
    TestEqual(TEXT("Effect ends at zero"), Settings.GetOpacity(1.0f), 0.0f);
    UCurveFloat* Curve = NewObject<UCurveFloat>();
    Curve->FloatCurve.AddKey(0.0f, 0.0f);
    Curve->FloatCurve.AddKey(1.0f, 1.0f);
    Settings.ExpandCurve = Curve;
    TestTrue(TEXT("Authored curve controls radius"),
        FMath::IsNearlyEqual(Settings.GetProgress(0.1f), 0.25f, UE_KINDA_SMALL_NUMBER));
    Settings.ExpandDuration = 0.0f;
    Settings.FadeOutDuration = 0.0f;
    TestEqual(TEXT("Zero expansion is instant"), Settings.GetProgress(0.0f), 1.0f);
    TestEqual(TEXT("Zero fade ends safely"), Settings.GetOpacity(0.2f), 0.0f);
    return true;
}
#endif
