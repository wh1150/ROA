#include "UI/Foundation/TerHUDNoiseRootLayout.h"

#include "Components/RetainerBox.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerHUDDeathPresentationTest, "Ter.UI.HUDNoise.DeathPresentation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerHUDDeathPresentationTest::RunTest(const FString& Parameters)
{
    UTerHUDNoiseRootLayout* HUD = NewObject<UTerHUDNoiseRootLayout>();
    HUD->HUDNoiseRetainer = NewObject<URetainerBox>(HUD);
    URetainerBox* Retainer = HUD->HUDNoiseRetainer;
    HUD->DeathBlinkDuration = 0.6f;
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

    TestTrue(TEXT("Shielded hit keeps original profile"),
        &HUD->GetNoiseProfile(ETerHUDNoiseEvent::Hit) == &HUD->HitNoise);
    TestTrue(TEXT("Unshielded hit uses independent profile"),
        &HUD->GetNoiseProfile(ETerHUDNoiseEvent::UnshieldedHit) == &HUD->UnshieldedHitNoise);
    TestTrue(TEXT("Shield break keeps its profile"),
        &HUD->GetNoiseProfile(ETerHUDNoiseEvent::ShieldBreak) == &HUD->ShieldBreakNoise);
    TestTrue(TEXT("Death keeps its profile"),
        &HUD->GetNoiseProfile(ETerHUDNoiseEvent::Death) == &HUD->DeathNoise);
    return true;
}
#endif
