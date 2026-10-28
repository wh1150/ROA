#include "Camera/Modifier/TerCameraModifier_DashScreen.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDashScreenEffectTest, "Ter.Camera.DashScreen.Math",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDashScreenEffectTest::RunTest(const FString& Parameters)
{
    TestEqual(TEXT("Camera right uses horizontal positive offset"),
        UTerCameraModifier_DashScreen::GetDirectionAxis(FVector::RightVector, FRotator::ZeroRotator),
        FVector2D(1.0, 0.0));
    TestEqual(TEXT("Camera left uses horizontal negative offset"),
        UTerCameraModifier_DashScreen::GetDirectionAxis(-FVector::RightVector, FRotator::ZeroRotator),
        FVector2D(-1.0, 0.0));
    TestEqual(TEXT("Forward places player above center"),
        UTerCameraModifier_DashScreen::GetDirectionAxis(FVector::ForwardVector, FRotator::ZeroRotator),
        FVector2D(0.0, -1.0));
    TestEqual(TEXT("Backward places player below center"),
        UTerCameraModifier_DashScreen::GetDirectionAxis(-FVector::ForwardVector, FRotator::ZeroRotator),
        FVector2D(0.0, 1.0));
    TestEqual(TEXT("Camera rotation changes direction basis"),
        UTerCameraModifier_DashScreen::GetDirectionAxis(FVector::ForwardVector, FRotator(0.0, 90.0, 0.0)),
        FVector2D(-1.0, 0.0));
    const FVector2D PlayerCenter(0.4, 0.6);
    const FVector2D Center = UTerCameraModifier_DashScreen::GetEllipseCenter(
        PlayerCenter, FVector2D(-1.0, 0.0), 0.2f, 2.0f);
    TestTrue(TEXT("Left dash player is left of ellipse center"), Center.X > PlayerCenter.X);
    TestTrue(TEXT("Offset is aspect corrected"), FMath::IsNearlyEqual(Center.X, 0.5, 0.0001));
    TestEqual(TEXT("Horizontal offset preserves vertical position"), Center.Y, PlayerCenter.Y);

    FTerDashScreenChannel Channel;
    Channel.Duration = 1.0f;
    Channel.Strength = 10.0f;
    TestEqual(TEXT("Default envelope starts clear"), Channel.Evaluate(0.0f, 0.0f), 0.0f);
    TestEqual(TEXT("Default envelope reaches peak"), Channel.Evaluate(0.15f, 0.0f), 10.0f);
    TestEqual(TEXT("Envelope ends clear"), Channel.Evaluate(1.0f, 0.0f), 0.0f);
    TestEqual(TEXT("Upgrade preserves current intensity"), Channel.Evaluate(0.0f, 3.0f), 3.0f);
    UCurveFloat* Curve = NewObject<UCurveFloat>();
    Curve->FloatCurve.AddKey(0.0f, 0.0f);
    Curve->FloatCurve.AddKey(0.5f, 0.25f);
    Curve->FloatCurve.AddKey(1.0f, 0.0f);
    Channel.Curve = Curve;
    TestEqual(TEXT("Custom normalized curve controls strength"), Channel.Evaluate(0.5f, 0.0f), 2.5f);
    Channel.Duration = 0.0f;
    TestEqual(TEXT("Disabled channel stays clear"), Channel.Evaluate(0.0f, 3.0f), 0.0f);
    return true;
}
#endif
