#include "Misc/AutomationTest.h"
#include "CommonTextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Curves/CurveFloat.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "Boss/TerBossArmorComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Input/HittestGrid.h"
#include "Rendering/DrawElements.h"
#include "Types/PaintArgs.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTargetTextRevealTest, "Ter.UI.TargetInfo.TextReveal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTargetTextRevealTest::RunTest(const FString& Parameters)
{
    UTerArmorInfoWidget* Disappear = NewObject<UTerArmorInfoWidget>();
    Disappear->bTargetChangeAnimation = true;
    Disappear->CornerScan.EraseDuration = 0.01f;
    Disappear->CornerScan.EraseStagger = 0.0f;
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
    Disappear->ScanInfoRowDisappearDuration = 0.08f;
    Disappear->ScanInfoDisappearBlinkInterval = 0.13f;
    TestEqual(TEXT("Short disappearance preserves two configured blink periods"),
        Disappear->GetScanInfoRowDisappearDuration(), 0.26f);
    Disappear->ScanInfoDisappearElapsed = 0.14f;
    TestTrue(TEXT("Second configured blink remains visible past the old duration"),
        Disappear->GetScanInfoRowDisappearAlpha(0, 123) > 0.0f);
    Disappear->ScanInfoRowDisappearDuration = 0.0f;
    TestEqual(TEXT("Zero duration still disables disappearance blinking"),
        Disappear->GetScanInfoRowDisappearDuration(), 0.0f);
    Disappear->ScanInfoRowDisappearDuration = 0.08f;
    Disappear->CornerScan.EraseDuration = 0.8f;
    Disappear->CornerScan.EraseStagger = 0.08f;
    Disappear->bTargetChangeAnimation = false;
    TestTrue(TEXT("Initial scan disappearance lasts through outer box shrink"),
        FMath::IsNearlyEqual(Disappear->GetScanInfoRowDisappearDuration(), 0.88f));
    Disappear->ScanInfoDisappearElapsed = 0.4f;
    TestTrue(TEXT("Scan row can blink again after the previously premature end"),
        Disappear->GetScanInfoRowDisappearAlpha(0, 123) > 0.0f);
    Disappear->bTargetChangeAnimation = true;
    TestTrue(TEXT("Scanned target reacquisition retains the same disappearance duration"),
        FMath::IsNearlyEqual(Disappear->GetScanInfoRowDisappearDuration(), 0.88f));
    TestTrue(TEXT("Scanned target can blink again past the old early cutoff"),
        Disappear->GetScanInfoRowDisappearAlpha(0, 123) > 0.0f);
    Disappear->bScanInfoMatchMarkerShrinkDuration = false;
    TestEqual(TEXT("BP can disable marker duration matching"),
        Disappear->GetScanInfoRowDisappearDuration(), 0.26f);

    Disappear->bScanInfoMatchMarkerShrinkDuration = true;
    const float TotalDisappear = Disappear->GetScanInfoDisappearDuration();
    Disappear->ScanInfoDisappearStaggerRatio = 0.65f;
    TestEqual(TEXT("Stronger stagger does not extend total disappearance"),
        Disappear->GetScanInfoDisappearDuration(), TotalDisappear);
    const float StaggerWindow = Disappear->GetScanInfoDisappearStaggerWindow();
    const float RowDuration = TotalDisappear - StaggerWindow;
    TestTrue(TEXT("Stagger reserves two blink periods"), RowDuration >= 0.26f);
    const float LastRowDelay = Disappear->GetScanInfoRowDelay(2, 123, StaggerWindow / 2.8f);
    TestTrue(TEXT("Later scan row starts perceptibly later"), LastRowDelay > 0.2f);
    Disappear->ScanInfoDisappearElapsed = RowDuration + 0.01f;
    TestEqual(TEXT("First row finishes while later rows still have time remaining"),
        Disappear->GetScanInfoRowDisappearAlpha(0, 123), 0.0f);
    bool bLaterRowRelights = false;
    for (float Time = RowDuration + 0.01f; Time < TotalDisappear; Time += 0.01f)
    {
        Disappear->ScanInfoDisappearElapsed = Time;
        bLaterRowRelights |= Disappear->GetScanInfoRowDisappearAlpha(2, 123) > 0.0f;
    }
    TestTrue(TEXT("Later row remains animated after first row disappears"), bLaterRowRelights);
    Disappear->ScanInfoDisappearElapsed = TotalDisappear;
    for (int32 Seed = 0; Seed < 32; ++Seed)
    {
        for (int32 Row = 0; Row < 3; ++Row)
        {
            TestEqual(TEXT("Every row completes within the unchanged total duration"),
                Disappear->GetScanInfoRowDisappearAlpha(Row, Seed), 0.0f);
        }
    }

    UTerArmorInfoWidget* SoftEnd = NewObject<UTerArmorInfoWidget>();
    SoftEnd->bScanInfoMatchMarkerShrinkDuration = false;
    SoftEnd->ScanInfoRowDisappearDuration = 0.4f;
    SoftEnd->ScanInfoRowDisappearInterval = 0.0f;
    SoftEnd->ScanInfoDisappearStaggerRatio = 0.0f;
    SoftEnd->ScanInfoDisappearBlinkInterval = 0.13f;
    UCurveFloat* HoldCurve = NewObject<UCurveFloat>(SoftEnd);
    HoldCurve->FloatCurve.AddKey(0.0f, 0.0f);
    HoldCurve->FloatCurve.AddKey(1.0f, 0.0f);
    SoftEnd->CornerScan.ScanInfoFadeCurve = HoldCurve;
    SoftEnd->ScanInfoDisappearElapsed = 0.13f * 0.49f;
    const float SoftOff = SoftEnd->GetScanInfoRowDisappearAlpha(0, 0);
    TestTrue(TEXT("Blink brightness approaches zero before its off edge"),
        SoftOff > 0.0f && SoftOff < 0.01f);
    SoftEnd->ScanInfoDisappearElapsed = 0.13f * 1.01f;
    const float SoftOn = SoftEnd->GetScanInfoRowDisappearAlpha(0, 0);
    TestTrue(TEXT("Relighting ramps from zero instead of jumping to full brightness"),
        SoftOn > 0.0f && SoftOn < 0.01f);
    SoftEnd->ScanInfoDisappearElapsed = 0.399f;
    TestTrue(TEXT("Final fade reaches near zero even when the assigned curve holds brightness"),
        SoftEnd->GetScanInfoRowDisappearAlpha(0, 0) < 0.001f);
    TestEqual(TEXT("Smooth ending does not extend total duration"),
        SoftEnd->GetScanInfoDisappearDuration(), 0.4f);
    SoftEnd->ScanInfoDisappearBlinkSoftness = 0.0f;
    SoftEnd->ScanInfoDisappearEndFadeDuration = 0.0f;
    TestEqual(TEXT("BP can restore the original hard blinking"),
        SoftEnd->GetScanInfoRowDisappearAlpha(0, 0), 1.0f);
    SoftEnd->ScanInfoDisappearElapsed = 0.4f;
    TestEqual(TEXT("Completed rows are fully transparent"),
        SoftEnd->GetScanInfoRowDisappearAlpha(0, 0), 0.0f);

    UTerArmorInfoWidget* VisualHUD = NewObject<UTerArmorInfoWidget>();
    UVerticalBox* VisualRoot = NewObject<UVerticalBox>(VisualHUD);
    UBorder* VisualBorder = NewObject<UBorder>(VisualHUD);
    UTextBlock* VisualText = NewObject<UTextBlock>(VisualHUD);
    UImage* VisualImage = NewObject<UImage>(VisualHUD);
    VisualRoot->AddChild(VisualBorder);
    VisualBorder->SetContent(VisualText);
    VisualRoot->AddChild(VisualImage);
    VisualHUD->MarkerNameText = VisualText;
    VisualBorder->SetBrushColor(FLinearColor(0.2f, 0.3f, 0.4f, 0.8f));
    VisualImage->SetColorAndOpacity(FLinearColor(0.4f, 0.3f, 0.2f, 0.7f));
    VisualImage->SetRenderOpacity(0.6f);
    VisualHUD->SetInfoText(VisualText, FText::FromString(TEXT("SCAN")), 0, true);
    VisualText->SetRenderOpacity(1.0f);
    VisualHUD->CacheScanInfoVisuals(VisualRoot);
    TestEqual(TEXT("Scan discovery caches images and border backgrounds"),
        VisualHUD->ScanInfoVisuals.Num(), 2);
    VisualHUD->MarkerTextElapsed = 1.0f / 30.0f;
    VisualHUD->UpdateScanInfoVisuals();
    TestEqual(TEXT("Image follows row appearance off pulse"),
        VisualImage->GetColorAndOpacity().A, 0.0f);
    TestEqual(TEXT("Border background follows row appearance off pulse"),
        VisualBorder->GetBrushColor().A, 0.0f);
    TestEqual(TEXT("Border does not multiply child text opacity"),
        VisualText->GetRenderOpacity(), 1.0f);
    VisualHUD->MarkerTextElapsed = 1.0f;
    VisualHUD->UpdateScanInfoVisuals();
    TestEqual(TEXT("Image restores Designer color alpha"),
        VisualImage->GetColorAndOpacity().A, 0.7f);
    TestEqual(TEXT("Border restores Designer brush alpha"),
        VisualBorder->GetBrushColor().A, 0.8f);
    TestEqual(TEXT("Image preserves Designer render opacity"),
        VisualImage->GetRenderOpacity(), 0.6f);
    VisualHUD->ScanInfoDisappearElapsed = 0.035f;
    VisualHUD->UpdateScanInfoVisuals();
    TestEqual(TEXT("Image follows row disappearance off pulse"),
        VisualImage->GetColorAndOpacity().A, 0.0f);
    TestEqual(TEXT("Border follows row disappearance off pulse"),
        VisualBorder->GetBrushColor().A, 0.0f);
    VisualHUD->bScanInfoBlinkImages = false;
    VisualHUD->UpdateScanInfoVisuals();
    TestEqual(TEXT("BP can disable image blinking independently"),
        VisualImage->GetColorAndOpacity().A, 0.7f);
    TestEqual(TEXT("Image setting does not disable border blinking"),
        VisualBorder->GetBrushColor().A, 0.0f);
    VisualHUD->bScanInfoBlinkImages = true;
    VisualHUD->bScanInfoBlinkBorders = false;
    VisualHUD->UpdateScanInfoVisuals();
    TestEqual(TEXT("BP can disable border blinking independently"),
        VisualBorder->GetBrushColor().A, 0.8f);
    TestEqual(TEXT("Border setting does not disable image blinking"),
        VisualImage->GetColorAndOpacity().A, 0.0f);
    VisualHUD->bScanInfoBlinkBorders = true;
    VisualHUD->ResetTextReveal();
    VisualHUD->MarkerTextElapsed = 1.0f;
    VisualHUD->UpdateScanInfoVisuals();
    TestEqual(TEXT("Reacquisition restores the original alpha without accumulation"),
        VisualImage->GetColorAndOpacity().A, 0.7f);

    UWorld* ShieldWorld = UWorld::CreateWorld(EWorldType::Game, false);
    AActor* ShieldOwner = ShieldWorld->SpawnActor<AActor>();
    UBossArmorComponent* ShieldArmor = NewObject<UBossArmorComponent>(ShieldOwner);
    FBossArmorEntryDefinition A, B;
    A.EntryId = TEXT("A");
    A.SpecialArmor = 2;
    A.StrongArmor = -1;
    B.EntryId = TEXT("B");
    B.SpecialArmor = 3;
    B.WeakArmor = 4;
    ShieldArmor->ArmorEntries = {A, B};
    ShieldArmor->RestoreArmor();
    UTerTargetInfoViewModel* Source = NewObject<UTerTargetInfoViewModel>();
    Source->Initialize(ShieldOwner, ShieldArmor, FText::GetEmpty(), {});
    const FString Summary = UTerTargetInfoWidget::MakeShieldSummary(Source).ToString();
    TestEqual(TEXT("Whole-target shields include every armor and clamp negatives"),
        Summary, TEXT("S5 H0 W4"));
    ShieldArmor->ResolveArmorHit(nullptr, 0, 0, 2, 0.0f);
    Source->RebuildArmorList(); // R2 snapshot; R3 replaces this with live entry events.
    TestTrue(TEXT("Shield changes appear in the next summary"),
        UTerTargetInfoWidget::MakeShieldSummary(Source).ToString().Contains(TEXT("S1")));
    ShieldWorld->DestroyWorld(false);

    TestEqual(TEXT("Unresolved characters use the palette"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("ENEMY"), 0, TEXT("X")), TEXT("XXXXX"));
    TestEqual(TEXT("Spaces survive scrambling"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("A B"), 0, TEXT("X")), TEXT("X X"));
    const FString Korean = UTerTargetInfoWidget::MakeScrambledText(TEXT("눈🙂"), 0.5f, TEXT("X"));
    TestTrue(TEXT("Korean and emoji resolve as complete characters"),
        Korean == TEXT("눈X") || Korean == TEXT("X🙂"));
    TestEqual(TEXT("Empty palette remains usable"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("ENEMY"), 0, TEXT("")), TEXT("?????"));

    TestEqual(TEXT("No characters restore before thirty percent"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("ENEMY"), 0.29f, TEXT("X")), TEXT("XXXXX"));
    const TArray<float> RestoreTimes = UTerTargetInfoWidget::GetGlyphRestoreProgress(
        UTerTargetInfoWidget::SplitTextCharacters(TEXT("ENEMY")), 0);
    TArray<float> SortedTimes = RestoreTimes;
    SortedTimes.Sort();
    TestEqual(TEXT("First character restores at thirty percent"), SortedTimes[0], 0.3f);
    TestEqual(TEXT("Last character restores at the end"), SortedTimes.Last(), 1.0f);
    for (int32 Index = 2; Index < SortedTimes.Num(); ++Index)
    {
        TestTrue(TEXT("Restoration intervals get shorter towards the end"),
            SortedTimes[Index] - SortedTimes[Index - 1]
            < SortedTimes[Index - 1] - SortedTimes[Index - 2]);
    }
    const FString Half = UTerTargetInfoWidget::MakeScrambledText(TEXT("ENEMY"), 0.5f, TEXT("X"));
    int32 RestoredCount = 0;
    for (TCHAR Character : Half) RestoredCount += Character != TEXT('X') ? 1 : 0;
    TestEqual(TEXT("Only one character restores at halfway"), RestoredCount, 1);
    const FString Later = UTerTargetInfoWidget::MakeScrambledText(TEXT("ENEMY"), 0.94f, TEXT("X"));
    RestoredCount = 0;
    for (int32 Index = 0; Index < Later.Len(); ++Index)
    {
        RestoredCount += Later[Index] != TEXT('X') ? 1 : 0;
        if (Half[Index] != TEXT('X')) TestEqual(TEXT("Restored glyph stays correct"),
            Later[Index], Half[Index]);
    }
    TestEqual(TEXT("More characters restore near the end"), RestoredCount, 4);
    TestEqual(TEXT("Complete text uses the original spelling"),
        UTerTargetInfoWidget::MakeScrambledText(TEXT("Enemy"), 1, TEXT("X")), TEXT("Enemy"));

    UTerArmorInfoWidget* Widget = NewObject<UTerArmorInfoWidget>();
    Widget->InfoKind = ETerTargetInfoKind::Armor;
    Widget->InfoPanel = NewObject<UVerticalBox>(Widget);
    Widget->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Complete;
    Widget->bTargetInfoEnabled = true;
    Widget->TextCompleteBlinkDuration = 0.0f;
    Widget->TextRevealDuration = 1.0f;
    Widget->TargetChangeTextRevealDuration = 0.2f;
    Widget->ScanInfoTextRevealDuration = 0.1f;
    Widget->ScanInfoTargetChangeTextRevealDuration = 0.05f;
    TestEqual(TEXT("Initial scan reveal is independent of normal text"),
        Widget->GetTextRevealDuration(true), 0.1f);
    TestEqual(TEXT("Initial lock-on uses its own reveal duration"),
        Widget->GetTextRevealDuration(), 1.0f);
    Widget->bTargetChangeAnimation = true;
    TestEqual(TEXT("Target change scan reveal uses its own duration"),
        Widget->GetTextRevealDuration(true), 0.05f);
    TestEqual(TEXT("Target changes use their independent reveal duration"),
        Widget->GetTextRevealDuration(), 0.2f);
    Widget->TargetChangeTextRevealDuration = -1.0f;
    TestEqual(TEXT("Negative target change duration resolves immediately"),
        Widget->GetTextRevealDuration(), 0.0f);
    Widget->TargetChangeTextRevealDuration = 0.2f;
    Widget->bTargetChangeAnimation = false;
    Widget->TextRowStartInterval = 0.3f;
    Widget->TextAppearBlinkDuration = 0.0f;
    Widget->TextAppearGlyphDelay = 0.0f;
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
    TestEqual(TEXT("Unresolved glyphs start at fifty percent opacity"),
        Widget->TextLines[0].GlyphAlphas[0], 0.5f);
    Widget->TextAppearBlinkDuration = 0.12f;
    Widget->TextRevealElapsed = 0.035f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Normal information text also blinks off"), First->GetRenderOpacity(), 0.0f);
    Widget->TextRevealElapsed = 0.065f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Normal information text lights again at unresolved opacity"),
        Widget->TextLines[0].GlyphAlphas[0], 0.5f);
    Widget->TextAppearGlyphDelay = 0.08f;
    FRandomStream AppearRandom(Widget->TextLines[0].RevealSeed ^ 0x45A1);
    TArray<float> AppearDelays;
    for (int32 Index = 0; Index < 5; ++Index)
    {
        AppearDelays.Add(AppearRandom.FRand() * Widget->TextAppearGlyphDelay);
    }
    int32 Earliest = 0;
    int32 Latest = 0;
    for (int32 Index = 1; Index < AppearDelays.Num(); ++Index)
    {
        if (AppearDelays[Index] < AppearDelays[Earliest]) Earliest = Index;
        if (AppearDelays[Index] > AppearDelays[Latest]) Latest = Index;
    }
    Widget->TextRevealElapsed = AppearDelays[Earliest];
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Earliest appearing character lights independently"),
        Widget->TextLines[0].GlyphAlphas[Earliest], 0.5f);
    TestEqual(TEXT("Later appearing character still waits"),
        Widget->TextLines[0].GlyphAlphas[Latest], 0.0f);
    TestTrue(TEXT("Appearance uses glyph painting without completion blink"),
        Widget->TextLines[0].GlyphLayout.IsValid());
    Widget->TextRevealElapsed = 1.0f;
    Widget->UpdateTextReveal(0.0f);
    TestFalse(TEXT("Decryption finishes back on the original text renderer"),
        Widget->TextLines[0].GlyphLayout.IsValid());
    TestEqual(TEXT("Appearance finishes fully visible"), First->GetRenderOpacity(), 1.0f);
    Widget->TextAppearGlyphDelay = 0.0f;
    Widget->TextRevealElapsed = 0.0f;
    Widget->TextAppearBlinkDuration = 0.0f;
    TestEqual(TEXT("Second line waits for its own delay"), Second->GetRenderOpacity(), 0.0f);
    Widget->UpdateTextReveal(0.4f);
    TestEqual(TEXT("Second begins before first completes"), Widget->TextLines[1].PaintAlpha, 1.0f);
    TestEqual(TEXT("First still resolving during second line"),
        First->GetText().ToString(), Half);
    int32 FirstIndex = 0;
    int32 LastIndex = 0;
    for (int32 Index = 0; Index < RestoreTimes.Num(); ++Index)
    {
        if (RestoreTimes[Index] == 0.3f) FirstIndex = Index;
        if (RestoreTimes[Index] == 1.0f) LastIndex = Index;
    }
    Widget->TextRevealElapsed = 0.75f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Restored characters become fully opaque before the row completes"),
        Widget->TextLines[0].GlyphAlphas[FirstIndex], 1.0f);
    TestEqual(TEXT("Other characters remain translucent until individually restored"),
        Widget->TextLines[0].GlyphAlphas[LastIndex], 0.5f);
    Widget->TextRevealElapsed = 0.4f;
    Widget->bTargetChangeAnimation = true;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Target change finishes with its shorter duration"),
        First->GetText().ToString(), TEXT("ENEMY"));
    Widget->bTargetChangeAnimation = false;
    Widget->LastTextShuffleStep = INDEX_NONE;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Initial lock-on keeps the independently slower duration"),
        First->GetText().ToString(), Half);
    Widget->SetInfoText(First, FText::FromString(TEXT("ALIEN")), 0);
    TestEqual(TEXT("Live updates preserve elapsed time"), Widget->TextRevealElapsed, 0.4f);
    Widget->UpdateTextReveal(1.0f);
    TestEqual(TEXT("Completion uses the latest original text"),
        First->GetText().ToString(), TEXT("ALIEN"));
    TestEqual(TEXT("All delayed rows finish"), Second->GetText().ToString(), TEXT("SHIELD"));
    Widget->TextCompleteBlinkDuration = 0.16f;
    const float FirstRestoreAt = UTerTargetInfoWidget::GetGlyphRestoreProgress(
        Widget->SplitTextCharacters(TEXT("ALIEN")), Widget->TextLines[0].RevealSeed)[0];
    Widget->TextRevealElapsed = FirstRestoreAt + Widget->TextCompleteBlinkDuration * 0.25f;
    Widget->UpdateTextReveal(0.0f);
    TestTrue(TEXT("Restored glyph blinks off"), Widget->TextLines[0].GlyphAlphas[0] < 0.001f);
    TestTrue(TEXT("Other glyphs retain their independent opacity"),
        !FMath::IsNearlyEqual(Widget->TextLines[0].GlyphAlphas[0],
            Widget->TextLines[0].GlyphAlphas[1]));
    TestEqual(TEXT("Korean and emoji retain two grapheme boundaries"),
        Widget->SplitTextCharacters(TEXT("눈🙂")).Num(), 2);
    TestTrue(TEXT("Native glyph layout replaces painting only while blinking"),
        Widget->TextLines[0].GlyphLayout.IsValid());
    FHittestGrid HitTestGrid;
    FSlateWindowElementList Elements(nullptr);
    const FPaintArgs PaintArgs(&Panel.Get(), HitTestGrid, FVector2D::ZeroVector, 0.0, 0.0f);
    Widget->PaintGlyphText(PaintArgs, FSlateRect(0, 0, 1000, 1000), Elements,
        0, FWidgetStyle(), true);
    TestEqual(TEXT("Glyph painting builds the native text layout"),
        Widget->TextLines[0].GlyphLayout->GetLineModels().Num(), 1);
    TestTrue(TEXT("Restored letter remains correct during its blink"),
        First->GetText().ToString().StartsWith(TEXT("A")));
    Widget->TextRevealElapsed += Widget->TextCompleteBlinkDuration * 0.25f;
    Widget->UpdateTextReveal(0.0f);
    TestTrue(TEXT("Restored glyph lights between pulses"),
        Widget->TextLines[0].GlyphAlphas[0] > 0.999f);
    Widget->TextRevealElapsed += Widget->TextCompleteBlinkDuration * 0.25f;
    Widget->UpdateTextReveal(0.0f);
    TestTrue(TEXT("Restored glyph has a second off pulse"),
        Widget->TextLines[0].GlyphAlphas[0] < 0.001f);
    Widget->TextRevealElapsed = 1.0f + Widget->TextCompleteBlinkDuration;
    Widget->UpdateTextReveal(0.0f);
    TestFalse(TEXT("Finished glyph animation returns to the original TextBlock"),
        Widget->TextLines[0].GlyphLayout.IsValid());
    TestTrue(TEXT("Completed row returns to full opacity"), First->GetRenderOpacity() > 0.999f);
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
    Widget->TextCompleteBlinkDuration = 0.0f;
    Widget->TextRevealDuration = 1.0f;
    Widget->ScanInfoTextRevealDuration = 1.0f;
    Widget->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Waiting;
    Widget->MarkerInfoPanel = NewObject<UVerticalBox>(Widget);
    UTextBlock* MarkerText = NewObject<UTextBlock>(Widget);
    CastChecked<UVerticalBox>(Widget->MarkerInfoPanel)->AddChildToVerticalBox(MarkerText);
    const TSharedRef<SWidget> MarkerPanel = Widget->MarkerInfoPanel->TakeWidget();
    Widget->SetInfoText(MarkerText, FText::FromString(TEXT("ENEMY")), 0, true);
    Widget->ResetTextReveal();
    Widget->TextLines.Last().RevealSeed = 0;
    Widget->ScreenBounds = FBox2D(FVector2D(10, 20), FVector2D(110, 120));
    Widget->MarkerPhase = ETerTargetMarkerPhase::Dot;
    Widget->UpdateMarkerInfo();
    Widget->UpdateTextReveal(0);
    TestFalse(TEXT("Initial dots have no scan information"), Widget->MarkerInfoPanel->IsVisible());
    TestFalse(TEXT("Initial dots never start scan text"), Widget->bMarkerTextStarted);
    Widget->MarkerPhase = ETerTargetMarkerPhase::RoundedSquare;
    Widget->ScanElapsed = Widget->GetScanInnerEndTime();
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
    Widget->TextAppearGlyphDelay = 0.08f;
    Widget->MarkerTextElapsed = AppearDelays[Earliest];
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Scan information also staggers character appearance"),
        Widget->TextLines.Last().GlyphAlphas[Latest], 0.0f);
    TestEqual(TEXT("First scan character appears independently"),
        Widget->TextLines.Last().GlyphAlphas[Earliest], 0.5f);
    Widget->TextAppearGlyphDelay = 0.0f;
    Widget->ScanInfoTextRevealDuration = 0.1f;
    Widget->MarkerTextElapsed = 0.2f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Short scan duration finishes while normal text duration stays long"),
        MarkerText->GetText().ToString(), TEXT("ENEMY"));
    Widget->ScanInfoTextRevealDuration = 1.0f;
    Widget->LastMarkerTextShuffleStep = INDEX_NONE;
    TestFalse(TEXT("Leader text still waits"), Widget->bTextRevealStarted);
    Widget->MarkerTextElapsed = 0.035f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Actual scan text blinks off while appearing"),
        MarkerText->GetRenderOpacity(), 0.0f);
    Widget->MarkerTextElapsed = 0.065f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Actual scan text lights again while appearing"),
        Widget->TextLines.Last().GlyphAlphas[0], 0.5f);
    Widget->MarkerTextElapsed = 0.0f;
    Widget->UpdateTextReveal(0.4f);
    TestEqual(TEXT("Marker text resolves on its own clock"),
        MarkerText->GetText().ToString(), Half);
    Widget->MarkerPhase = ETerTargetMarkerPhase::Shrink;
    Widget->UpdateMarkerInfo();
    TestEqual(TEXT("Shrink waits for scan text completion blinking"),
        Widget->ScanInfoDisappearElapsed, -1.0f);
    Widget->MarkerPhase = ETerTargetMarkerPhase::Settled;
    Widget->UpdateMarkerInfo();
    TestTrue(TEXT("Settled marker preserves unfinished completion blinking"),
        Widget->MarkerInfoPanel->IsVisible());
    Widget->MarkerTextElapsed = Widget->GetScanInfoRevealEndTime();
    Widget->UpdateMarkerInfo();
    TestEqual(TEXT("Disappearance starts after the last completion blink"),
        Widget->ScanInfoDisappearElapsed, 0.0f);
    Widget->ScanInfoDisappearElapsed = 0.035f;
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Scan panel preserves independent row opacity"),
        Widget->MarkerInfoPanel->GetRenderOpacity(), 1.0f);
    TestEqual(TEXT("Actual scan text blinks off during shrink"),
        MarkerText->GetRenderOpacity(), 0.0f);
    Widget->ScanInfoDisappearElapsed = 0.065f;
    Widget->UpdateTextReveal(0.0f);
    TestTrue(TEXT("Actual scan text lights again before disappearing"),
        Widget->TextLines.Last().PaintAlpha > 0.0f);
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
    UTerArmorInfoWidget* HealthHUD = NewObject<UTerArmorInfoWidget>();
    HealthHUD->InfoKind = ETerTargetInfoKind::WholeTarget;
    UVerticalBox* HealthContent = NewObject<UVerticalBox>(HealthHUD);
    UProgressBar* HealthBar = NewObject<UProgressBar>(HealthHUD);
    HealthContent->AddChildToVerticalBox(HealthBar);
    HealthHUD->InfoPanel = HealthContent;
    HealthHUD->TargetHealthPanel = HealthBar;
    const TSharedRef<SWidget> HealthSlate = HealthContent->TakeWidget();
    HealthHUD->bTargetInfoEnabled = true;
    HealthHUD->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Complete;
    HealthHUD->UpdateTextReveal(0.0f);
    HealthHUD->UpdateTextReveal(0.04f);
    TestTrue(TEXT("Health appearance has its first off pulse"),
        HealthBar->GetRenderOpacity() < 0.001f);
    HealthHUD->UpdateTextReveal(0.04f);
    TestTrue(TEXT("Health appearance lights between pulses"),
        HealthBar->GetRenderOpacity() > 0.999f);
    HealthHUD->UpdateTextReveal(0.04f);
    TestTrue(TEXT("Health appearance has its second off pulse"),
        HealthBar->GetRenderOpacity() < 0.001f);
    HealthHUD->UpdateTextReveal(0.04f);
    HealthBar->SetPercent(0.5f);
    HealthHUD->SetHealthBarPlacement(ETerTargetHealthPlacement::AboveTarget);
    HealthHUD->UpdateTextReveal(0.0f);
    TestTrue(TEXT("HP updates and movement do not restart appearance"),
        HealthBar->GetRenderOpacity() > 0.999f);
    HealthHUD->ResetTextReveal();
    TestEqual(TEXT("New activation resets health visibility"), HealthBar->GetRenderOpacity(), 0.0f);
    HealthHUD->HealthAppearBlinkDuration = 0.0f;
    HealthHUD->UpdateTextReveal(0.0f);
    TestTrue(TEXT("Zero health blink duration shows the bar immediately"),
        HealthBar->GetRenderOpacity() > 0.999f);

    // 진행 중 원문 길이·시드·문자 목록이 바뀌어도 이전 글자나 복원 순서가 남지 않는다.
    Widget->InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
    Widget->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Complete;
    Widget->bTargetChangeAnimation = false;
    Widget->TextRevealDuration = 1.0f;
    Widget->TextRevealElapsed = 0.4f;
    Widget->TextAppearBlinkDuration = 0.0f;
    const FString ChangingTexts[] = { TEXT("눈🙂"), TEXT("ENEMY"), TEXT("E") };
    for (const FString& ChangingText : ChangingTexts)
    {
        Widget->SetInfoText(First, FText::FromString(ChangingText), 0);
        Widget->TextLines[0].RevealSeed = 77;
        Widget->LastTextShuffleStep = INDEX_NONE;
        Widget->UpdateTextReveal(0.0f);
        TestEqual(TEXT("Live text changes preserve current decryption progress"),
            First->GetText().ToString(),
            UTerTargetInfoWidget::MakeScrambledText(ChangingText, 0.4f, TEXT("X"), 77));
        TestEqual(TEXT("Shorter text leaves no trailing glyphs in the paint data"),
            Widget->TextLines[0].DisplayGlyphs.Num(),
            UTerTargetInfoWidget::SplitTextCharacters(ChangingText).Num());
    }
    Widget->SetInfoText(First, FText::FromString(TEXT("ENEMY")), 0);
    Widget->TextScrambleCharacters = TEXT("Z");
    Widget->ResetTextReveal();
    Widget->UpdateTextReveal(0.0f);
    TestEqual(TEXT("Restart uses the updated scramble alphabet"),
        First->GetText().ToString(), TEXT("ZZZZZ"));

    // CommonUI 스타일을 사용해도 글자별 미복원/복원 투명도를 동일하게 적용한다.
    UTerArmorInfoWidget* StyledHUD = NewObject<UTerArmorInfoWidget>();
    UVerticalBox* StyledRoot = NewObject<UVerticalBox>(StyledHUD);
    UCommonTextBlock* StyledText = NewObject<UCommonTextBlock>(StyledHUD);
    StyledText->SetStyle(LoadClass<UCommonTextStyle>(nullptr,
        TEXT("/Game/Ter/UI/Style/CTS_BodySmall.CTS_BodySmall_C")));
    StyledRoot->AddChildToVerticalBox(StyledText);
    StyledHUD->InfoPanel = StyledRoot;
    StyledHUD->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Complete;
    StyledHUD->bTargetInfoEnabled = true;
    StyledHUD->TextRevealDuration = 1.0f;
    StyledHUD->TextAppearBlinkDuration = 0.0f;
    StyledHUD->TextCompleteBlinkDuration = 0.0f;
    StyledHUD->TextAppearGlyphDelay = 0.0f;
    StyledHUD->TextScrambleCharacters = TEXT("X");
    const TSharedRef<SWidget> StyledSlate = StyledRoot->TakeWidget();
    StyledHUD->SetInfoText(StyledText, FText::FromString(TEXT("ENEMY")), 0);
    StyledHUD->TextLines.Last().RevealSeed = 0;
    StyledHUD->UpdateTextReveal(0.0f);
    TestEqual(TEXT("CommonTextBlock starts with scrambled text"),
        StyledText->GetText().ToString(), TEXT("XXXXX"));
    TestTrue(TEXT("CommonTextBlock uses per-glyph opacity during reveal"),
        StyledHUD->TextLines.Last().GlyphLayout.IsValid());
    TestEqual(TEXT("CommonTextBlock original does not cover the glyph opacity"),
        StyledText->GetRenderOpacity(), 0.0f);
    for (float Alpha : StyledHUD->TextLines.Last().GlyphAlphas)
    {
        TestEqual(TEXT("CommonTextBlock unresolved glyphs are fifty percent"), Alpha, 0.5f);
    }
    const TArray<float>& StyledProgress = StyledHUD->TextLines.Last().RestoreProgress;
    int32 FirstRestoredIndex = 0;
    for (int32 Index = 1; Index < StyledProgress.Num(); ++Index)
    {
        if (StyledProgress[Index] < StyledProgress[FirstRestoredIndex]) FirstRestoredIndex = Index;
    }
    const float FirstRestore = StyledProgress[FirstRestoredIndex];
    StyledHUD->TextRevealElapsed = FirstRestore + 0.001f;
    StyledHUD->UpdateTextReveal(0.0f);
    TestEqual(TEXT("CommonTextBlock restored glyph becomes fully opaque"),
        StyledHUD->TextLines.Last().GlyphAlphas[FirstRestoredIndex], 1.0f);
    StyledHUD->TextRevealElapsed = 2.0f;
    StyledHUD->UpdateTextReveal(0.0f);
    TestFalse(TEXT("CommonTextBlock releases temporary paint after completion"),
        StyledHUD->TextLines.Last().GlyphLayout.IsValid());
    TestEqual(TEXT("CommonTextBlock returns to normal full-opacity rendering"),
        StyledText->GetRenderOpacity(), 1.0f);
    return true;
}
#endif
