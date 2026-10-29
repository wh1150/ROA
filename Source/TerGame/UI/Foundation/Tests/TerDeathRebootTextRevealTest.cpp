#include "UI/Death/TerRebootWidget.h"
#include "UI/Foundation/TerUITextRevealExtension.h"
#include "Components/TextBlock.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDeathRebootTextRevealTest,
    "Ter.UI.DeathReboot.TEST.SharedTextReveal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDeathRebootTextRevealTest::RunTest(const FString& Parameters)
{
    UClass* WidgetClass = LoadClass<UTerRebootWidget>(nullptr,
        TEXT("/Game/Ter/UI/FrontEnd/DeathScreen/WBP_Reboot.WBP_Reboot_C"));
    if (!TestNotNull(TEXT("Reboot extension BP exists"), WidgetClass)) return false;
    UTerRebootWidget* Host = NewObject<UTerRebootWidget>(GetTransientPackage(), WidgetClass);
    UTextBlock* Text = NewObject<UTextBlock>(Host);
    const FText Original = FText::FromString(TEXT("REBOOT SYSTEM READY"));
    Text->SetText(Original);
    Text->SetRenderOpacity(0.8f);
    UTerUITextRevealExtension& Reveal = Host->GetOrAddExtension<UTerUITextRevealExtension>();
    FTerUITextRevealSettings Settings;
    Settings.Duration = 0.2f;
    Settings.AppearBlinkDuration = Settings.CompleteBlinkDuration = 0.0f;
    Reveal.Play(Text, Settings, 0.1f);
    TestTrue(TEXT("Delayed row requests common extension tick"), Reveal.RequiresTick());
    Reveal.Tick(FGeometry(), 0.05f);
    TestEqual(TEXT("Row remains hidden until its delay"), Text->GetRenderOpacity(), 0.0f);
    Reveal.Tick(FGeometry(), 0.1f);
    TestTrue(TEXT("Decoding uses unresolved opacity"),
        FMath::IsNearlyEqual(Text->GetRenderOpacity(), 0.8f * Settings.UnresolvedOpacity));
    Reveal.Tick(FGeometry(), 0.3f);
    TestTrue(TEXT("Completion restores exact original text"), Text->GetText().EqualTo(Original));
    TestEqual(TEXT("Completion restores base opacity"), Text->GetRenderOpacity(), 0.8f);
    TestFalse(TEXT("Completed rows stop ticking"), Reveal.RequiresTick());
    Reveal.Play(Text, Settings, 0.0f);
    Reveal.Tick(FGeometry(), 0.05f);
    Reveal.StopAll();
    TestFalse(TEXT("Exit stops all pending text work"), Reveal.RequiresTick());
    TestTrue(TEXT("Exit restores undecoded source for reuse"), Text->GetText().EqualTo(Original));
    TestEqual(TEXT("Exit restores base opacity"), Text->GetRenderOpacity(), 0.8f);
    Reveal.Play(Text, Settings, 0.0f);
    Reveal.Tick(FGeometry(), 0.25f);
    TestTrue(TEXT("Re-entry reveals the original rather than scrambled source"),
        Text->GetText().EqualTo(Original));
    return true;
}
#endif
