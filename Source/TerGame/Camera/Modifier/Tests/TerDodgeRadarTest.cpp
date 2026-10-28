#include "Camera/Effect/TerDodgeRadarSettings.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDodgeRadarTest, "Ter.Camera.DodgeRadar.Timing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDodgeRadarTest::RunTest(const FString& Parameters)
{
    FTerDodgeRadarSettings Settings;
    Settings.RevealDuration = 0.2f;
    Settings.RingInterval = 0.3f;
    Settings.HoldDuration = 0.5f;
    Settings.BlinkDuration = 0.6f;
    Settings.BlinkCount = 3;
    TestEqual(TEXT("Default radii are meters"), Settings.RingRadiiMeters, FVector(3.0, 6.0, 10.0));
    TestTrue(TEXT("Farther ring color is darker"), Settings.RingBrightness.X > Settings.RingBrightness.Y
        && Settings.RingBrightness.Y > Settings.RingBrightness.Z);
    const FVector First = Settings.GetRingProgress(0.1f);
    TestTrue(TEXT("Only first ring initially appears"), First.X > 0.0 && First.Y == 0.0 && First.Z == 0.0);
    const FVector Second = Settings.GetRingProgress(0.4f);
    TestTrue(TEXT("First holds while second appears"), Second.X == 1.0 && Second.Y > 0.0 && Second.Z == 0.0);
    const FVector Third = Settings.GetRingProgress(0.7f);
    TestTrue(TEXT("Third appears after first two"), Third.X == 1.0 && Third.Y == 1.0 && Third.Z > 0.0);
    TestEqual(TEXT("All three remain visible during hold"), Settings.GetRingProgress(1.0f), FVector(1.0));
    TestEqual(TEXT("Hold is opaque"), Settings.GetOpacity(1.0f), 1.0f);
    TestEqual(TEXT("First off phase"), Settings.GetOpacity(1.41f), 0.0f);
    TestEqual(TEXT("Blink returns visible before completion"), Settings.GetOpacity(1.51f), 1.0f);
    TestEqual(TEXT("End remains invisible"), Settings.GetOpacity(2.0f), 0.0f);
    Settings.BlinkDuration = 0.0f;
    TestEqual(TEXT("Zero blink duration ends without division"), Settings.GetOpacity(1.4f), 0.0f);
    return true;
}
#endif
