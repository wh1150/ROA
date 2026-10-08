#include "Misc/AutomationTest.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "UI/TargetInfo/TerTargetInfoComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTargetTextRevealTest, "Ter.UI.TargetInfo.TextReveal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTargetTextRevealTest::RunTest(const FString& Parameters)
{
    UTerArmorInfoWidget* Disappear = NewObject<UTerArmorInfoWidget>();
    TestEqual(TEXT("Scan row remains hidden before its appearance delay"),
        Disappear->GetScanInfoRowAppearAlpha(-0.01f), 0.0f);
    TestEqual(TEXT("Appearing row blinks off at thirty FPS"),
        Disappear->GetScanInfoRowAppearAlpha(1.0f / 30.0f), 0.0f);
    TestEqual(TEXT("Appearing row lights again at thirty FPS"),
        Disappear->GetScanInfoRowAppearAlpha(2.0f / 30.0f), 1.0f);
    TestEqual(TEXT("Completed appearance stays visible"),
        Disappear->GetScanInfoRowAppearAlpha(0.12f), 1.0f);
    const float ThirdRowDelay = Disappear->GetScanInfoRowDelay(2, 123, 0.035f);
    TestTrue(TEXT("Appearance delay retains per-row timing variation"),
        ThirdRowDelay >= 0.042f && ThirdRowDelay <= 0.098f);
    Disappear->MarkerAnimation = ETerTargetMarkerAnimation::CornerScan;
    Disappear->MarkerPhase = ETerTargetMarkerPhase::Shrink;
    Disappear->ScanInfoDisappearElapsed = 0.035f;
    TestEqual(TEXT("First scan row blinks off"),
        Disappear->GetScanInfoRowDisappearAlpha(0, 123), 0.0f);
    TestEqual(TEXT("Later scan row waits independently"),
        Disappear->GetScanInfoRowDisappearAlpha(2, 123), 1.0f);
    Disappear->ScanInfoDisappearElapsed = 0.065f;
    TestTrue(TEXT("Blinking scan row lights up again before disappearing"),
        Disappear->GetScanInfoRowDisappearAlpha(0, 123) > 0.0f);
    Disappear->ScanInfoDisappearElapsed = 0.12f;
    TestEqual(TEXT("Finished scan row stays hidden"),
        Disappear->GetScanInfoRowDisappearAlpha(0, 123), 0.0f);
    Disappear->MarkerPhase = ETerTargetMarkerPhase::Settled;
    Disappear->ScanInfoDisappearElapsed = 0.065f;
    Disappear->CornerScan.EraseDuration = 0.01f;
    Disappear->CornerScan.EraseStagger = 0.0f;
    TestTrue(TEXT("Short marker erase cannot truncate row blinking"),
        Disappear->GetScanInfoRowDisappearAlpha(0, 123) > 0.0f);
    Disappear->ScanInfoDisappearElapsed = 1.0f / 30.0f;
    TestEqual(TEXT("Thirty FPS captures the off pulse"),
        Disappear->GetScanInfoRowDisappearAlpha(0, 123), 0.0f);
    Disappear->ScanInfoDisappearElapsed = 2.0f / 30.0f;
    TestTrue(TEXT("Thirty FPS captures the next on pulse"),
        Disappear->GetScanInfoRowDisappearAlpha(0, 123) > 0.0f);

    UTerTargetInfoComponent* Source = NewObject<UTerTargetInfoComponent>();
    FTerTargetArmorBinding A, B;
    A.Shields = {{ETerArmorShieldType::SkillShield, 2}, {ETerArmorShieldType::HardShield, -1}};
    B.Shields = {{ETerArmorShieldType::SkillShield, 3}, {ETerArmorShieldType::WeakShield, 4}};
    Source->SetArmorList({A, B});
    const FString Summary = UTerTargetInfoWidget::MakeShieldSummary(Source).ToString();
    TestEqual(TEXT("Whole-target shields include every armor and clamp negatives"),
        Summary, TEXT("S5 H0 W4"));
    Source->SetArmorShieldValue(1, ETerArmorShieldType::SkillShield, 1);
    TestTrue(TEXT("Shield changes appear in the next summary"),
        UTerTargetInfoWidget::MakeShieldSummary(Source).ToString().Contains(TEXT("S3")));

    TestEqual(TEXT("Unresolved characters use the palette"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("ENEMY"), 0, TEXT("X")), TEXT("XXXXX"));
    TestEqual(TEXT("Spaces survive scrambling"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("A B"), 0, TEXT("X")), TEXT("X X"));
    TestEqual(TEXT("Korean and emoji resolve as complete characters"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("눈🙂"), 0.5f, TEXT("X")), TEXT("눈X"));
    TestEqual(TEXT("Empty palette remains usable"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("ENEMY"), 0, TEXT("")), TEXT("?????"));

    TestEqual(TEXT("A later character resolves before earlier positions"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("ENEMY"), 0.4f, TEXT("X")), TEXT("EXXXY"));
    TestEqual(TEXT("Resolved positions remain correct at a later time"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("ENEMY"), 0.8f, TEXT("X")), TEXT("ENXXY"));
    TestEqual(TEXT("Complete text uses the original spelling"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("Enemy"), 1, TEXT("X")), TEXT("Enemy"));

    UTerArmorInfoWidget* Widget = NewObject<UTerArmorInfoWidget>();
    Widget->InfoKind = ETerTargetInfoKind::Armor;
    Widget->InfoPanel = NewObject<UVerticalBox>(Widget);
    Widget->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Complete;
    Widget->bTargetInfoEnabled = true;
    Widget->TextRevealDuration = 1.0f;
    Widget->TextRowStartInterval = 0.3f;
    Widget->TextAppearBlinkDuration = 0.0f;
    Widget->TextScrambleCharacters = TEXT("X");
    UTextBlock* First = NewObject<UTextBlock>(Widget);
    UTextBlock* Second = NewObject<UTextBlock>(Widget);
    CastChecked<UVerticalBox>(Widget->InfoPanel)->AddChildToVerticalBox(First);
    CastChecked<UVerticalBox>(Widget->InfoPanel)->AddChildToVerticalBox(Second);
    // IsVisible은 UObject 속성만 보지 않으므로 실제 Slate 패널을 생성해 유지한다.
    const TSharedRef<SWidget> Panel = Widget->InfoPanel->TakeWidget();
    Widget->SetInfoText(First, FText::FromString(TEXT("ENEMY")), 0);
    Widget->TextLines.Last().RevealSeed = 0;
    Widget->SetInfoText(Second, FText::FromString(TEXT("SHIELD")), 1);
    Widget->UpdateTextReveal(0);
    TestEqual(TEXT("First line starts scrambled"), First->GetText().ToString(), TEXT("XXXXX"));
    Widget->TextAppearBlinkDuration = 0.12f;
    Widget->TextRevealElapsed = 0.035f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Normal information text also blinks off"), First->GetRenderOpacity(), 0.0f);
    Widget->TextRevealElapsed = 0.065f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Normal information text lights again"), First->GetRenderOpacity(), 1.0f);
    Widget->TextRevealElapsed = 0.0f;
    Widget->TextAppearBlinkDuration = 0.0f;
    TestEqual(TEXT("Second line waits for its own delay"), Second->GetRenderOpacity(), 0.0f);
    Widget->UpdateTextReveal(0.4f);
    TestEqual(TEXT("Second begins before first completes"), Second->GetRenderOpacity(), 1.0f);
    TestEqual(TEXT("First still resolving during second line"),
        First->GetText().ToString(), TEXT("EXXXY"));
    Widget->SetInfoText(First, FText::FromString(TEXT("ALIEN")), 0);
    TestEqual(TEXT("Live updates preserve elapsed time"), Widget->TextRevealElapsed, 0.4f);
    Widget->UpdateTextReveal(1.0f);
    TestEqual(TEXT("Completion uses the latest original text"),
        First->GetText().ToString(), TEXT("ALIEN"));
    TestEqual(TEXT("All delayed rows finish"), Second->GetText().ToString(), TEXT("SHIELD"));
    Widget->ResetTextReveal();
    TestEqual(TEXT("Reactivation clears the text clock"), Widget->TextRevealElapsed, 0.0f);
    TestEqual(TEXT("Reactivation hides the later row"), Second->GetRenderOpacity(), 0.0f);
    Widget->bTargetInfoEnabled = false;
    Widget->UpdateTextReveal(5);
    TestFalse(TEXT("Hidden HUD never starts text animation"), Widget->bTextRevealStarted);
    Widget->bTargetInfoEnabled = true;
    Widget->TextRevealDuration = 0;
    Widget->UpdateTextReveal(0);
    TestEqual(TEXT("Zero duration immediately restores the original"),
        First->GetText().ToString(), TEXT("ALIEN"));
    TestEqual(TEXT("Zero duration preserves row start delays"), Second->GetRenderOpacity(), 0.0f);

    // 네모 옆 텍스트는 리드라인 표시를 기다리지 않고 네모 단계에서만 재생한다.
    Widget->InfoKind = ETerTargetInfoKind::WholeTarget;
    Widget->TextRevealDuration = 1.0f;
    Widget->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Waiting;
    Widget->MarkerInfoPanel = NewObject<UVerticalBox>(Widget);
    UTextBlock* MarkerText = NewObject<UTextBlock>(Widget);
    CastChecked<UVerticalBox>(Widget->MarkerInfoPanel)->AddChildToVerticalBox(MarkerText);
    const TSharedRef<SWidget> MarkerPanel = Widget->MarkerInfoPanel->TakeWidget();
    Widget->SetInfoText(MarkerText, FText::FromString(TEXT("ENEMY")), 0, true);
    Widget->ResetTextReveal();
    Widget->TextLines.Last().RevealSeed = 0;
    Widget->ScreenBounds = FBox2D(FVector2D(10, 20), FVector2D(110, 120));
    Widget->MarkerPhase = ETerTargetMarkerPhase::Circle;
    Widget->UpdateMarkerInfo();
    Widget->UpdateTextReveal(0);
    TestFalse(TEXT("Circle has no temporary information"), Widget->MarkerInfoPanel->IsVisible());
    TestFalse(TEXT("Circle never starts marker text"), Widget->bMarkerTextStarted);
    Widget->MarkerPhase = ETerTargetMarkerPhase::RoundedSquare;
    Widget->MarkerInfoPanel->ForceLayoutPrepass();
    Widget->UpdateMarkerInfo();
    TestEqual(TEXT("Visible scan information reserves one avoidance area"),
        Widget->ExtraAvoidanceBounds.Num(), 1);
    if (!Widget->ExtraAvoidanceBounds.IsEmpty())
    {
        const FVector2D Min = Widget->MarkerInfoPanel->GetRenderTransform().Translation;
        TestEqual(TEXT("Scan obstacle follows the current marker position"),
            Widget->ExtraAvoidanceBounds[0].Min, Min);
        TestEqual(TEXT("Scan obstacle follows the widget's designed size"),
            Widget->ExtraAvoidanceBounds[0].GetSize(), Widget->MarkerInfoPanel->GetDesiredSize());
    }
    Widget->UpdateTextReveal(0);
    TestTrue(TEXT("Forming square starts temporary information"), Widget->bMarkerTextStarted);
    TestEqual(TEXT("Marker text starts before the leader"),
        MarkerText->GetText().ToString(), TEXT("XXXXX"));
    TestFalse(TEXT("Leader text still waits"), Widget->bTextRevealStarted);
    Widget->MarkerTextElapsed = 0.035f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Actual scan text blinks off while appearing"),
        MarkerText->GetRenderOpacity(), 0.0f);
    Widget->MarkerTextElapsed = 0.065f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Actual scan text lights again while appearing"),
        MarkerText->GetRenderOpacity(), 1.0f);
    Widget->MarkerTextElapsed = 0.0f;
    Widget->UpdateTextReveal(0.4f);
    TestEqual(TEXT("Marker text resolves on its own clock"),
        MarkerText->GetText().ToString(), TEXT("EXXXY"));
    Widget->MarkerPhase = ETerTargetMarkerPhase::Shrink;
    Widget->UpdateMarkerInfo();
    Widget->ScanInfoDisappearElapsed = 0.035f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Scan panel preserves independent row opacity"),
        Widget->MarkerInfoPanel->GetRenderOpacity(), 1.0f);
    TestEqual(TEXT("Actual scan text blinks off during shrink"),
        MarkerText->GetRenderOpacity(), 0.0f);
    Widget->ScanInfoDisappearElapsed = 0.065f;
    Widget->UpdateTextReveal(0.0f);
    TestTrue(TEXT("Actual scan text lights again before disappearing"),
        MarkerText->GetRenderOpacity() > 0.0f);
    Widget->MarkerPhase = ETerTargetMarkerPhase::Settled;
    Widget->UpdateMarkerInfo();
    TestTrue(TEXT("Settled marker keeps pending scan row animation visible"),
        Widget->MarkerInfoPanel->IsVisible());
    Widget->ScanInfoDisappearElapsed = Widget->GetScanInfoDisappearDuration();
    Widget->ExtraAvoidanceBounds.Reset();
    Widget->UpdateMarkerInfo();
    TestTrue(TEXT("Hidden scan information reserves no avoidance area"),
        Widget->ExtraAvoidanceBounds.IsEmpty());
    TestFalse(TEXT("Settled dot has no temporary information"),
        Widget->MarkerInfoPanel->IsVisible());
    Widget->SetInfoText(MarkerText, Widget->TextLines.Last().FinalText, 2, false);
    TestEqual(TEXT("Reused text updates its row even when content is unchanged"),
        Widget->TextLines.Last().Row, 2);
    TestFalse(TEXT("Reused text updates its animation clock ownership"),
        Widget->TextLines.Last().bMarkerText);
    return true;
}
#endif
