#include "UI/Foundation/TerHUDNoiseSurfaceWidget.h"

#include "Components/RetainerBox.h"
#include "Misc/AutomationTest.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Curves/CurveFloat.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerHUDDeathPresentationTest, "Ter.UI.HUDNoise.DeathPresentation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerHUDDeathPresentationTest::RunTest(const FString& Parameters)
{
    UTerHUDNoiseSurfaceWidget* HUD = NewObject<UTerHUDNoiseSurfaceWidget>();
    HUD->HUDRetainer = NewObject<URetainerBox>(HUD);
    URetainerBox* Retainer = HUD->HUDRetainer;
    HUD->DeathBlinkDuration = 0.6f;
    HUD->DeathBlinkDelay = 0.0f;
    HUD->DeathBlinkCount = 3;
    HUD->ResetDeathPresentation();
    HUD->bDeathStarted = true;

    // 노이즈 MI가 없어도 HUD 전체의 사망 블링크와 종료는 독립적으로 완료한다.
    HUD->UpdateDeathBlink(0.0f);
    TestEqual(TEXT("Death blink starts visible"), Retainer->GetRenderOpacity(), 1.0f);
    HUD->UpdateDeathBlink(0.11f);
    TestEqual(TEXT("Death blink turns off"), Retainer->GetRenderOpacity(), 0.0f);
    TestFalse(TEXT("Blink does not collapse early"), HUD->bDeathComplete);
    HUD->UpdateDeathBlink(0.10f);
    TestEqual(TEXT("Death blink returns visible"), Retainer->GetRenderOpacity(), 1.0f);
    HUD->UpdateDeathBlink(0.40f);
    TestTrue(TEXT("Death completes after duration"), HUD->bDeathComplete);
    TestEqual(TEXT("Death collapses HUD group"), Retainer->GetVisibility(), ESlateVisibility::Collapsed);
    TestFalse(TEXT("Completion bypasses retainer capture"), Retainer->IsRetainRendering());
    const float CompletedElapsed = HUD->DeathElapsed;
    HUD->UpdateDeathBlink(1.0f);
    TestEqual(TEXT("Completion is not processed again"), HUD->DeathElapsed, CompletedElapsed);

    HUD->ResetDeathPresentation();
    TestEqual(TEXT("Reset restores opacity"), Retainer->GetRenderOpacity(), 1.0f);
    TestEqual(TEXT("Reset restores BP visibility"), Retainer->GetVisibility(), HUD->ShownDeathHUDVisibility);
    TestFalse(TEXT("Reset clears death latch"), HUD->bDeathStarted);
    HUD->DeathBlinkDuration = 0.0f;
    HUD->bDeathStarted = true;
    HUD->UpdateDeathBlink(0.0f);
    TestTrue(TEXT("Zero duration hides immediately"), HUD->bDeathComplete);

    HUD->ResetDeathPresentation();
    HUD->DeathBlinkDelay = 0.5f;
    HUD->DeathBlinkDuration = 0.6f;
    HUD->bDeathStarted = true;
    HUD->UpdateDeathBlink(0.4f);
    TestEqual(TEXT("Death delay keeps HUD fully visible"), Retainer->GetRenderOpacity(), 1.0f);
    TestFalse(TEXT("Delay does not complete death presentation"), HUD->bDeathComplete);
    HUD->UpdateDeathBlink(0.21f);
    TestEqual(TEXT("Blink starts using only time beyond delay"), Retainer->GetRenderOpacity(), 0.0f);
    HUD->UpdateDeathBlink(0.5f);
    TestTrue(TEXT("Death completes after delay plus blink duration"), HUD->bDeathComplete);

    HUD->ResetDeathPresentation();
    HUD->DeathBlinkDuration = 0.0f;
    HUD->bDeathStarted = true;
    HUD->UpdateDeathBlink(0.49f);
    TestFalse(TEXT("Zero blink duration still respects start delay"), HUD->bDeathComplete);
    HUD->UpdateDeathBlink(0.02f);
    TestTrue(TEXT("Zero blink duration collapses after delay"), HUD->bDeathComplete);

    TestTrue(TEXT("Shielded hit keeps original profile"),
        &HUD->GetNoiseProfile(ETerHUDNoiseEvent::Hit) == &HUD->HitNoise);
    TestTrue(TEXT("Unshielded hit uses independent profile"),
        &HUD->GetNoiseProfile(ETerHUDNoiseEvent::UnshieldedHit) == &HUD->UnshieldedHitNoise);
    TestTrue(TEXT("Shield break keeps its profile"),
        &HUD->GetNoiseProfile(ETerHUDNoiseEvent::ShieldBreak) == &HUD->ShieldBreakNoise);
    TestTrue(TEXT("Death keeps its profile"),
        &HUD->GetNoiseProfile(ETerHUDNoiseEvent::Death) == &HUD->DeathNoise);

    HUD->ResetDeathPresentation();
    HUD->EffectMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Ter/UI/Style/Materials/Instances/HUD/MI_HUD_TornNoise.MI_HUD_TornNoise"));
    if (!TestNotNull(TEXT("HUD noise material exists"), HUD->EffectMaterial.Get())) return false;
    const TSharedRef<SWidget> RetainerSlate = Retainer->TakeWidget();
    FTerHUDNoiseProfile StrongHit;
    StrongHit.Strength = 1.5f;
    HUD->StartNoise(StrongHit);
    TestEqual(TEXT("Noise strength can exceed one"), HUD->ActiveStrength, 1.5f);
    if (!TestNotNull(TEXT("Noise MID is created"), HUD->NoiseMID.Get())) return false;
    // 피격·쉴드 파괴·사망은 모두 같은 시작/종료/기간/커브 계산을 사용한다.
    for (const FTerHUDNoiseProfile* Source : {&HUD->HitNoise, &HUD->UnshieldedHitNoise,
        &HUD->ShieldBreakNoise, &HUD->DeathNoise})
    {
        HUD->StopNoise();
        FTerHUDNoiseProfile Profile = *Source;
        Profile.Duration = 0.4f;
        Profile.Curve = nullptr;
        HUD->StartNoise(Profile);
        TestEqual(TEXT("Every profile starts at its own strength"), HUD->ActiveStrength, Profile.Strength);
        HUD->UpdateNoise(0.2f);
        TestEqual(TEXT("Every profile linearly blends toward its own end"), HUD->ActiveStrength,
            FMath::Lerp(Profile.Strength, Profile.EndStrength, 0.5f));
        HUD->ActiveProfile.Curve = NewObject<UCurveFloat>();
        HUD->ActiveProfile.Curve->FloatCurve.AddKey(0.0f, 0.75f);
        HUD->ActiveProfile.Curve->FloatCurve.AddKey(1.0f, 0.75f);
        HUD->UpdateNoise(0.01f);
        TestEqual(TEXT("Every profile uses its curve"), HUD->ActiveStrength,
            FMath::Lerp(Profile.Strength, Profile.EndStrength, 0.75f));
        TestEqual(TEXT("Common strength reaches the material"),
            HUD->NoiseMID->K2_GetScalarParameterValue(TEXT("NoiseStrength")), HUD->ActiveStrength);
        HUD->Elapsed = Profile.Duration;
        TestEqual(TEXT("Every profile finishes at exact end strength"), HUD->GetNoiseStrength(), Profile.EndStrength);
        HUD->UpdateNoise(0.0f);
        TestEqual(TEXT("Every profile stops after its duration"), HUD->ActiveDuration, 0.0f);
    }
    FTerHUDNoiseProfile ZeroStart;
    ZeroStart.Strength = 0.0f;
    ZeroStart.EndStrength = 0.75f;
    ZeroStart.Duration = 0.5f;
    HUD->StartNoise(ZeroStart);
    HUD->UpdateNoise(0.1f);
    TestTrue(TEXT("Zero start can still animate toward a positive end"), HUD->ActiveDuration > 0.0f);
    TestEqual(TEXT("Zero start still advances the shader clock"),
        HUD->NoiseMID->K2_GetScalarParameterValue(TEXT("NoiseAge")), 0.1f);
    TestTrue(TEXT("Zero start increases through the common blend"),
        FMath::IsNearlyEqual(HUD->ActiveStrength, 0.15f));
    HUD->StopNoise();
    return true;
}
#endif
