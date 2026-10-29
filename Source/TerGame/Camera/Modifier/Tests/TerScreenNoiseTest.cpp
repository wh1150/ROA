#include "Camera/Modifier/TerCameraModifier_Effects.h"
#include "Curves/CurveFloat.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerScreenNoiseTest, "Ter.Camera.ScreenNoise.TEST.Lifetime",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerScreenNoiseTest::RunTest(const FString& Parameters)
{
    FTerCameraScreenNoiseSettings Settings;
    Settings.StartStrength = 1.5f;
    Settings.EndStrength = 0.5f;
    Settings.Duration = 1.0f;
    TestEqual(TEXT("Death noise preserves strength above one"), Settings.EvaluateStrength(0.0f), 1.5f);
    TestEqual(TEXT("Linear noise envelope"), Settings.EvaluateStrength(0.5f), 1.0f);
    TestEqual(TEXT("Duration always releases the effect"), Settings.EvaluateStrength(1.0f), 0.0f);
    Settings.Curve = NewObject<UCurveFloat>();
    Settings.Curve->FloatCurve.AddKey(0.0f, 0.25f);
    Settings.Curve->FloatCurve.AddKey(1.0f, 0.25f);
    TestEqual(TEXT("BP curve controls the intermediate envelope"), Settings.EvaluateStrength(0.5f), 1.25f);
    TestEqual(TEXT("Curve cannot change the initial endpoint"), Settings.EvaluateStrength(0.0f), 1.5f);
    Settings.Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Ter/VFX/Screen/DeathNoise/MI_DeathWorldTornNoisePP.MI_DeathWorldTornNoisePP"));
    if (!TestNotNull(TEXT("Death world PP instance exists"), Settings.Material.Get())) return false;
    UTerCameraModifier_Effects* Modifier = NewObject<UTerCameraModifier_Effects>();
    UObject* First = NewObject<UCurveFloat>();
    UObject* Second = NewObject<UCurveFloat>();
    Modifier->PlayScreenNoise(First, Settings);
    if (!TestNotNull(TEXT("Playback creates the scene MID"), Modifier->ScreenNoiseMID.Get())) return false;
    UMaterialInstanceDynamic* MID = Modifier->ScreenNoiseMID;
    Modifier->PlayScreenNoise(Second, Settings);
    TestEqual(TEXT("Same material reuses its active MID"), Modifier->ScreenNoiseMID.Get(), MID);
    Modifier->StopScreenNoise(First);
    TestEqual(TEXT("Old widget cannot stop the newer request"), Modifier->ScreenNoiseMID.Get(), MID);
    Modifier->SetCinematicBlocked(true);
    TestEqual(TEXT("Death presentation survives gameplay cinematic suppression"), Modifier->ScreenNoiseMID.Get(), MID);
    Modifier->StopScreenNoise(Second);
    TestNull(TEXT("Screen exit releases MID"), Modifier->ScreenNoiseMID.Get());
    TestNull(TEXT("Screen exit releases parent reference"), Modifier->ScreenNoiseSettings.Material.Get());
    Settings.Duration = 0.0f;
    Modifier->PlayScreenNoise(First, Settings);
    TestNull(TEXT("Zero duration skips rendering"), Modifier->ScreenNoiseMID.Get());
    return true;
}
#endif
