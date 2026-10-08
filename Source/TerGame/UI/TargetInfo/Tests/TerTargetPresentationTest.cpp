#include "Misc/AutomationTest.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "UI/TargetInfo/TerTargetInfoComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Curves/CurveFloat.h"
#include "UObject/UnrealType.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTargetPresentationTest, "Ter.UI.TargetInfo.Presentation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTargetPresentationTest::RunTest(const FString& Parameters)
{
    UTerArmorInfoWidget* DetailsWidget = NewObject<UTerArmorInfoWidget>();
    DetailsWidget->SetMarkerAnimation(ETerTargetMarkerAnimation::CornerScan,
        FTerTargetCornerScanSettings());
    TestFalse(TEXT("Corner scan hides legacy armor scale corners"),
        DetailsWidget->ArmorPresentation.bUsesScaleAnimation);
    DetailsWidget->SetArmorPresentation(FTerTargetInfoPresentation());
    TestFalse(TEXT("Presentation replacement preserves animation visibility"),
        DetailsWidget->ArmorPresentation.bUsesScaleAnimation);
#if WITH_EDITOR
    DetailsWidget->MarkerAnimation = ETerTargetMarkerAnimation::Scale;
    FPropertyChangedEvent AnimationChanged(FindFProperty<FProperty>(
        UTerTargetInfoWidget::StaticClass(), TEXT("MarkerAnimation")));
    DetailsWidget->PostEditChangeProperty(AnimationChanged);
    TestTrue(TEXT("Details enum change restores armor scale corners"),
        DetailsWidget->ArmorPresentation.bUsesScaleAnimation);
#endif

    UTerTargetInfoComponent* Target = NewObject<UTerTargetInfoComponent>();
    UTerArmorInfoWidget* HUD = NewObject<UTerArmorInfoWidget>();
    HUD->InfoKind = ETerTargetInfoKind::WholeTarget;
    HUD->LockOnTarget = Target;
    HUD->InfoPanel = NewObject<UVerticalBox>(HUD);
    UTextBlock* Text = NewObject<UTextBlock>(HUD);
    Text->SetText(FText::FromString(TEXT("Target")));
    CastChecked<UVerticalBox>(HUD->InfoPanel)->AddChildToVerticalBox(Text);
    const TSharedRef<SWidget> Panel = HUD->InfoPanel->TakeWidget();
    HUD->InfoPanel->ForceLayoutPrepass();
    HUD->ScreenBounds = FBox2D(FVector2D(100, 300), FVector2D(400, 500));
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1000, 800),
        FSlateLayoutTransform(1.0f));

    FTerTargetInfoPresentation Settings;
    HUD->SetTargetPresentation(Settings);
    TestFalse(TEXT("Default leader starts detached"), HUD->IsInfoAttached());
    HUD->UpdateMarker(Geometry, 10.0f);
    TestTrue(TEXT("Default marker settles as a dot"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Settled);

    Settings.LeaderStart = ETerTargetLeaderStartMode::AttachedThenDetach;
    Settings.MarkerEnd = ETerTargetMarkerEndMode::KeepBox;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateMarker(Geometry, 10.0f);
    TestTrue(TEXT("Persistent box stops at Hold"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Hold);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    const FVector2D AttachedPosition = HUD->InfoPositionRatio * Geometry.GetLocalSize();
    TestEqual(TEXT("Panel attaches above the marker's upper-left edge"), AttachedPosition,
        FVector2D(100 + Settings.AttachedBorderPadding,
            300 - HUD->InfoPanel->GetDesiredSize().Y - Settings.AttachedBorderPadding));
    Settings.AttachedBorderPadding = 12.0f;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateMarker(Geometry, 10.0f);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    const FVector2D PaddedPosition = HUD->InfoPositionRatio * Geometry.GetLocalSize();
    TestEqual(TEXT("Inner padding keeps border left edge aligned"),
        PaddedPosition.X - Settings.AttachedBorderPadding, 100.0);
    TestEqual(TEXT("Inner padding keeps border bottom edge on marker top"),
        PaddedPosition.Y + HUD->InfoPanel->GetDesiredSize().Y + Settings.AttachedBorderPadding,
        300.0);
    HUD->UpdateInfoReveal(0.0f);
    HUD->UpdateLeader(Geometry, 0.0f);
    TestTrue(TEXT("Attached information is revealed before separation"),
        HUD->InfoRevealPhase == UTerTargetInfoWidget::EInfoRevealPhase::Complete);
    TestEqual(TEXT("Attached information has no leader"), HUD->LeaderAlpha, 0.0f);
    HUD->UpdateInfoPlacement(Geometry, Settings.AttachedHoldDuration + 0.01f);
    TestFalse(TEXT("Attached leader separates after its own delay"), HUD->IsInfoAttached());
    TestTrue(TEXT("Separation keeps an initialized position for interpolation"),
        HUD->bHasInfoPosition);

    Settings.DisplayMode = ETerTargetInfoDisplayMode::MarkerBox;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateMarker(Geometry, 10.0f);
    HUD->UpdateInfoPlacement(Geometry, 10.0f);
    TestTrue(TEXT("Marker-box information never detaches"), HUD->IsInfoAttached());
    HUD->ResetMarkerAnimation();
    TestTrue(TEXT("Reactivation keeps a persistent box rather than a dot"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Hold);

    UTerArmorInfoWidget* Armor = NewObject<UTerArmorInfoWidget>();
    Armor->ParentHUD = HUD;
    Armor->LockOnTarget = Target;
    Armor->ScreenBounds = HUD->ScreenBounds;
    HUD->ArmorWidgets.Add(Armor);
    FTerTargetInfoPresentation ArmorSettings;
    Armor->SetArmorPresentation(ArmorSettings);
    Armor->UpdateMarker(Geometry, 10.0f);
    TestTrue(TEXT("Armor can shrink while the whole-target box stays"),
        Armor->MarkerPhase == ETerTargetMarkerPhase::Settled);
    TestFalse(TEXT("Armor leader mode is independent of the target box"), Armor->IsInfoAttached());
    Settings.DisplayMode = ETerTargetInfoDisplayMode::LeaderLine;
    Settings.MarkerEnd = ETerTargetMarkerEndMode::ShrinkToDot;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateMarker(Geometry, 10.0f);
    ArmorSettings.MarkerEnd = ETerTargetMarkerEndMode::KeepBox;
    Armor->SetArmorPresentation(ArmorSettings);
    Armor->UpdateMarker(Geometry, 10.0f);
    TestTrue(TEXT("Armor can keep its box while the whole target shrinks"),
        Armor->MarkerPhase == ETerTargetMarkerPhase::Hold);

    Armor->MarkerThickness = 7.0f;
    Armor->TextRevealDuration = 1.7f;
    Armor->MarkerHoldDuration = 5.0f;
    Armor->ArmorWidgetLinePlacement = ETerInfoLinePlacement::AboveLine;
    HUD->ArmorWidgetLinePlacement = ETerInfoLinePlacement::BelowLine;
    TestTrue(TEXT("Armor line placement uses its own WBP setting"),
        Armor->GetInfoLinePlacement() == ETerInfoLinePlacement::AboveLine);
    const float ArmorTimeBefore = Armor->MarkerElapsed;
    HUD->SetMarkerAnimation(ETerTargetMarkerAnimation::CornerScan, FTerTargetCornerScanSettings());
    TestEqual(TEXT("Changing target animation keeps armor instances"), HUD->ArmorWidgets.Num(), 1);
    TestTrue(TEXT("Changing target animation keeps armor animation style"),
        Armor->MarkerAnimation == ETerTargetMarkerAnimation::Scale);
    TestEqual(TEXT("Changing target animation keeps armor clock"),
        Armor->MarkerElapsed, ArmorTimeBefore);
    TestEqual(TEXT("Armor thickness stays independent"), Armor->MarkerThickness, 7.0f);
    TestEqual(TEXT("Armor text duration stays independent"), Armor->TextRevealDuration, 1.7f);
    TestEqual(TEXT("Armor hold duration stays independent"), Armor->MarkerHoldDuration, 5.0f);
    TestTrue(TEXT("Armor presentation uses its own KeepBox"),
        Armor->GetPresentation().MarkerEnd == ETerTargetMarkerEndMode::KeepBox);
    HUD->SetMarkerAnimation(ETerTargetMarkerAnimation::Scale, FTerTargetCornerScanSettings());
    HUD->MarkerPhase = ETerTargetMarkerPhase::Settled;
    ArmorSettings.MarkerEnd = ETerTargetMarkerEndMode::ShrinkToDot;
    Armor->SetArmorPresentation(ArmorSettings);
    Armor->UpdateMarker(Geometry, 0.01f);
    TestTrue(TEXT("Scale armor does not inherit settled parent clock"),
        Armor->MarkerPhase == ETerTargetMarkerPhase::Dot);

    // Square 종료 후 접근하며, 점은 결합 직후 마지막 점등을 마치고 사라진다.
    Settings.MarkerEnd = ETerTargetMarkerEndMode::KeepBox;
    Settings.CornerDuration = 0.4f;
    Settings.CornerDotBlinkInterval = 0.2f;
    HUD->MarkerStageDuration = 0.1f;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateMarker(Geometry, 0.39f);
    TestTrue(TEXT("Corner animation waits until the square is fully straight"),
        HUD->CornerElapsed < 0.0f);
    TestFalse(TEXT("Dots are absent before the completed square"), HUD->IsCornerDotVisible());
    HUD->UpdateMarker(Geometry, 0.02f);
    TestTrue(TEXT("Corner clock starts at entry to Hold"),
        HUD->CornerElapsed >= 0.0f && HUD->CornerElapsed < 0.02f);
    TestTrue(TEXT("Dots light up during approach"), HUD->IsCornerDotVisible());
    const float FirstProgress = HUD->GetCornerProgress();
    HUD->UpdateMarker(Geometry, 0.11f);
    TestFalse(TEXT("Dots blink off during the second half cycle"), HUD->IsCornerDotVisible());
    TestTrue(TEXT("Corners approach monotonically"), HUD->GetCornerProgress() > FirstProgress);
    HUD->UpdateMarker(Geometry, 0.1f);
    TestTrue(TEXT("Dots blink on during the next cycle"), HUD->IsCornerDotVisible());
    HUD->UpdateMarker(Geometry, 0.2f);
    TestEqual(TEXT("Corners stop exactly at the box"), HUD->GetCornerProgress(), 1.0f);
    TestTrue(TEXT("Dots stay on briefly when the corners attach"), HUD->IsCornerDotVisible());
    HUD->UpdateMarker(Geometry, 0.03f);
    TestFalse(TEXT("Dots disappear after the final lit interval"), HUD->IsCornerDotVisible());
    HUD->UpdateMarker(Geometry, 1.0f);
    TestEqual(TEXT("Corner approach does not loop"), HUD->GetCornerProgress(), 1.0f);
    UCurveFloat* MovementCurve = NewObject<UCurveFloat>();
    MovementCurve->FloatCurve.AddKey(0.0f, 0.0f);
    MovementCurve->FloatCurve.AddKey(0.5f, 0.25f);
    MovementCurve->FloatCurve.AddKey(1.0f, 0.8f);
    Settings.CornerMovementCurve = MovementCurve;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateMarker(Geometry, 0.6f);
    TestTrue(TEXT("BP movement curve controls approach"),
        FMath::IsNearlyEqual(HUD->GetCornerProgress(), 0.25f, KINDA_SMALL_NUMBER));
    HUD->UpdateMarker(Geometry, 0.2f);
    TestEqual(TEXT("Curve still finishes exactly attached"), HUD->GetCornerProgress(), 1.0f);
    Settings.CornerDuration = 0.0f;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateMarker(Geometry, 0.41f);
    TestEqual(TEXT("Zero duration attaches immediately"), HUD->GetCornerProgress(), 1.0f);
    TestFalse(TEXT("Zero duration never flashes dots"), HUD->IsCornerDotVisible());
    Settings.bAnimateCorners = false;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateMarker(Geometry, 0.41f);
    TestFalse(TEXT("Disabled corner animation has no dots"), HUD->IsCornerDotVisible());

    // 전체 이름·체력만 고정하며, 리드라인 복귀와 장갑의 독립 배치를 보장한다.
    HUD->SetHealthBarPlacement(ETerTargetHealthPlacement::ScreenTopCenter);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    const FVector2D PanelSize = HUD->InfoPanel->GetDesiredSize();
    TestEqual(TEXT("Health panel centers at the top"),
        FVector2D(HUD->InfoPositionRatio * Geometry.GetLocalSize()),
        FVector2D((1000.0 - PanelSize.X) * 0.5, HUD->HealthBarTopMargin));
    HUD->UpdateLeader(Geometry, 0.0f);
    TestEqual(TEXT("Fixed health panel has no leader"), HUD->LeaderAlpha, 0.0f);
    HUD->UpdateInfoReveal(0.0f);
    TestEqual(TEXT("Fixed health content does not wait for a leader"),
        HUD->InfoPanel->GetRenderOpacity(), 1.0f);
    HUD->ScreenBounds.Init();
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestTrue(TEXT("Screen-fixed health remains visible for an offscreen target"),
        HUD->InfoPanel->IsVisible());
    HUD->SetHealthBarPlacement(ETerTargetHealthPlacement::AboveTarget);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestFalse(TEXT("Above-target health hides without projected bounds"),
        HUD->InfoPanel->IsVisible());
    HUD->ScreenBounds = FBox2D(FVector2D(100, 300), FVector2D(400, 500));
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestEqual(TEXT("Health panel follows the top center of target bounds"),
        FVector2D(HUD->InfoPositionRatio * Geometry.GetLocalSize()),
        FVector2D(250.0 - PanelSize.X * 0.5, 300.0 - PanelSize.Y - HUD->HealthBarHeadGap));
    Armor->SetHealthBarPlacement(ETerTargetHealthPlacement::ScreenTopCenter);
    TestFalse(TEXT("Armor ignores whole-target health placement"), Armor->IsHealthInfoFixed());
    HUD->SetHealthBarPlacement(ETerTargetHealthPlacement::LeaderLine);
    TestFalse(TEXT("Leader-line placement restores the existing placement path"),
        HUD->IsHealthInfoFixed());

    // 상자 부착 테두리는 분리 후 두 번 깜빡이며 줄고, 정보 내용은 계속 표시한다.
    Settings.DisplayMode = ETerTargetInfoDisplayMode::LeaderLine;
    Settings.LeaderStart = ETerTargetLeaderStartMode::AttachedThenDetach;
    Settings.AttachedHoldDuration = 0.05f;
    Settings.AttachedBorderFadeDuration = 0.2f;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateMarker(Geometry, 10.0f);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    HUD->UpdateInfoReveal(0.0f);
    TestEqual(TEXT("Attached panel has a full border"), HUD->GetInfoBorderAlpha(), 1.0f);
    HUD->UpdateInfoPlacement(Geometry, 0.06f);
    HUD->UpdateInfoReveal(0.0f);
    TestFalse(TEXT("Panel detaches before border fade"), HUD->IsInfoAttached());
    TestEqual(TEXT("Border starts fading from visible"), HUD->GetInfoBorderAlpha(), 1.0f);
    HUD->UpdateInfoReveal(0.05f);
    TestTrue(TEXT("Border blinks off"), HUD->GetInfoBorderAlpha() < 0.001f);
    HUD->UpdateInfoReveal(0.05f);
    TestTrue(TEXT("Border blinks back on with less opacity"),
        FMath::IsNearlyEqual(HUD->GetInfoBorderAlpha(), 0.5f, KINDA_SMALL_NUMBER));
    HUD->UpdateInfoReveal(0.1f);
    TestEqual(TEXT("Detached border disappears permanently"), HUD->GetInfoBorderAlpha(), 0.0f);
    TestEqual(TEXT("Border disappearance keeps content visible"),
        HUD->InfoPanel->GetRenderOpacity(), 1.0f);
    Settings.DisplayMode = ETerTargetInfoDisplayMode::MarkerBox;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateMarker(Geometry, 10.0f);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    HUD->UpdateInfoReveal(0.0f);
    TestEqual(TEXT("Persistent marker-box panel keeps its border"),
        HUD->GetInfoBorderAlpha(), 1.0f);
    HUD->SetHealthBarPlacement(ETerTargetHealthPlacement::AboveTarget);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    HUD->UpdateInfoReveal(0.0f);
    TestEqual(TEXT("Above-target health never has an attached border"),
        HUD->GetInfoBorderAlpha(), 0.0f);

    // 축소형 마크 박스는 점으로 변할 때 부착을 해제하고 선택한 목적지로 넘긴다.
    Settings.MarkerEnd = ETerTargetMarkerEndMode::ShrinkToDot;
    HUD->SetTargetPresentation(Settings);
    HUD->MarkerPhase = ETerTargetMarkerPhase::Hold;
    HUD->MarkerExpansion = 1.0f;
    HUD->SetHealthBarPlacement(ETerTargetHealthPlacement::ScreenTopCenter);
    TestFalse(TEXT("Shrinking-box health waits attached before shrink"), HUD->IsHealthInfoFixed());
    TestTrue(TEXT("Shrinking-box panel starts attached"), HUD->IsInfoAttached());
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    HUD->UpdateInfoReveal(0.0f);
    HUD->MarkerPhase = ETerTargetMarkerPhase::Shrink;
    HUD->MarkerExpansion = 0.1f;
    TestFalse(TEXT("Shrink releases marker-box attachment"), HUD->IsInfoAttached());
    TestTrue(TEXT("Shrink enables selected fixed destination"), HUD->IsHealthInfoFixed());
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestEqual(TEXT("Shrink moves health to screen top instead of marker center"),
        FVector2D(HUD->InfoPositionRatio * Geometry.GetLocalSize()),
        FVector2D((1000.0 - PanelSize.X) * 0.5, HUD->HealthBarTopMargin));
    HUD->SetHealthBarPlacement(ETerTargetHealthPlacement::AboveTarget);
    HUD->MarkerPhase = ETerTargetMarkerPhase::Settled;
    HUD->MarkerExpansion = 0.0f;
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestEqual(TEXT("Settled dot keeps health above target instead of at its center"),
        FVector2D(HUD->InfoPositionRatio * Geometry.GetLocalSize()),
        FVector2D(250.0 - PanelSize.X * 0.5, 300.0 - PanelSize.Y - HUD->HealthBarHeadGap));
    HUD->SetHealthBarPlacement(ETerTargetHealthPlacement::LeaderLine);
    TestFalse(TEXT("Settled marker-box uses leader placement when selected"), HUD->IsInfoAttached());
    TestFalse(TEXT("Leader placement is not fixed after shrink"), HUD->IsHealthInfoFixed());
    FTerTargetCornerScanSettings Scan;
    Settings.MarkerEnd = ETerTargetMarkerEndMode::KeepBox;
    HUD->SetTargetPresentation(Settings);
    HUD->SetMarkerAnimation(ETerTargetMarkerAnimation::CornerScan, Scan);
    HUD->UpdateMarker(Geometry, Scan.DotDuration * 0.5f);
    TestTrue(TEXT("Corner scan starts with dots"), HUD->MarkerPhase == ETerTargetMarkerPhase::Dot);
    TestFalse(TEXT("Scan text waits for inner blink and fade"), HUD->IsScanInfoReady());
    TestFalse(TEXT("Leader waits while inner dots expand"), HUD->IsLeaderReady());
    HUD->UpdateMarker(Geometry, Scan.DotDuration + Scan.InnerExpandDuration
        - HUD->ScanElapsed + 0.001f);
    TestTrue(TEXT("Leader begins as soon as inner dots arrive"), HUD->IsLeaderReady());
    TestTrue(TEXT("Leader can begin before outer corners complete"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::RoundedSquare);
    TestFalse(TEXT("Leader arrival does not reveal scan text early"), HUD->IsScanInfoReady());
    HUD->UpdateMarker(Geometry, Scan.DotDuration + Scan.GrowDuration - HUD->ScanElapsed + 0.001f);
    TestTrue(TEXT("Armor gate opens when outer corners complete"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Hold);
    TestFalse(TEXT("Outer completion does not prematurely reveal scan text"), HUD->IsScanInfoReady());
    HUD->UpdateMarker(Geometry, HUD->GetScanInnerEndTime() - HUD->ScanElapsed + 0.001f);
    TestTrue(TEXT("Scan text begins after inner fade completes"), HUD->IsScanInfoReady());
    HUD->UpdateMarker(Geometry, HUD->GetScanEraseStartTime() - HUD->ScanElapsed + 0.001f);
    TestTrue(TEXT("Corner scan erases even if legacy KeepBox is set"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Shrink);
    TestFalse(TEXT("Corner scan releases attached information on erase"), HUD->IsInfoAttached());
    TestTrue(TEXT("Leader endpoint begins moving inward during erase"),
        HUD->MarkerExpansion < 1.0f && HUD->MarkerExpansion > 0.0f);
    TestEqual(TEXT("Clockwise perimeter reaches upper-right corner"),
        HUD->GetMarkerPerimeterPoint(300.0), FVector2D(400.0, 300.0));
    TestEqual(TEXT("Clockwise perimeter wraps across upper-left corner"),
        HUD->GetMarkerPerimeterPoint(-10.0), FVector2D(100.0, 310.0));
    UTerArmorInfoWidget* ScanArmor = NewObject<UTerArmorInfoWidget>();
    ScanArmor->ParentHUD = HUD;
    ScanArmor->LockOnTarget = Target;
    ScanArmor->ScreenBounds = HUD->ScreenBounds;
    ScanArmor->SetMarkerAnimation(ETerTargetMarkerAnimation::CornerScan, Scan);
    ScanArmor->UpdateMarker(Geometry, 0.01f);
    TestTrue(TEXT("Armor clock stays independent while parent erases"),
        ScanArmor->MarkerPhase == ETerTargetMarkerPhase::Dot);
    HUD->UpdateMarker(Geometry, 10.0f);
    TestTrue(TEXT("All corner strokes eventually disappear"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Settled);
    FVector2D Start, Elbow, End, Connection;
    HUD->GetLeaderPoints(Geometry, 0.0f, Start, Elbow, End, Connection);
    TestEqual(TEXT("Erased marker connects leader to render bounds center"),
        Start, HUD->ScreenBounds.GetCenter());
    Settings.bShowAttachedBorder = false;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    HUD->bWasInfoBorderAttached = true;
    TestEqual(TEXT("Border toggle removes only the border"), HUD->GetInfoBorderAlpha(), 0.0f);
    Settings.bShowAttachedBorder = true;
    HUD->SetTargetPresentation(Settings);
    HUD->bWasInfoBorderAttached = true;
    TestEqual(TEXT("Border toggle can restore attached border"), HUD->GetInfoBorderAlpha(), 1.0f);
    UCurveFloat* ScanCurve = NewObject<UCurveFloat>();
    ScanCurve->FloatCurve.AddKey(0.0f, 0.2f);
    ScanCurve->FloatCurve.AddKey(0.5f, 0.8f);
    ScanCurve->FloatCurve.AddKey(1.0f, 0.8f);
    TestEqual(TEXT("Custom stage progress uses curve value"),
        HUD->EvaluateScanProgress(ScanCurve, 0.5f), 0.8f);
    TestEqual(TEXT("Custom progress still starts at zero"),
        HUD->EvaluateScanProgress(ScanCurve, 0.0f), 0.0f);
    TestEqual(TEXT("Custom progress still finishes exactly"),
        HUD->EvaluateScanProgress(ScanCurve, 1.0f), 1.0f);
    Scan.LeaderConvergeCurve = ScanCurve;
    HUD->SetMarkerAnimation(ETerTargetMarkerAnimation::CornerScan, Scan);
    HUD->UpdateMarker(Geometry, HUD->GetScanEraseStartTime()
        + (Scan.EraseDuration + Scan.EraseStagger) * 0.5f);
    TestTrue(TEXT("Leader converge curve controls inward progress"),
        FMath::IsNearlyEqual(HUD->MarkerExpansion, 0.2f, KINDA_SMALL_NUMBER));
    HUD->GetLeaderPoints(Geometry, 0.0f, Start, Elbow, End, Connection);
    TestTrue(TEXT("Partially converged leader lies inside render bounds"),
        HUD->ScreenBounds.IsInside(Start));
    HUD->ResetMarkerAnimation();
    TestTrue(TEXT("Corner scan restarts on reveal"), HUD->MarkerPhase == ETerTargetMarkerPhase::Dot);
    Scan.InnerExpandDuration = 10.0f;
    Scan.InnerBlinkDuration = 0.0f;
    Scan.InnerFadeDuration = 0.0f;
    HUD->SetMarkerAnimation(ETerTargetMarkerAnimation::CornerScan, Scan);
    TestTrue(TEXT("Inner arrival is clamped before outer completion"),
        HUD->GetScanInnerEndTime() < Scan.DotDuration + Scan.GrowDuration);
    Settings.DisplayMode = ETerTargetInfoDisplayMode::LeaderLine;
    Settings.LeaderStart = ETerTargetLeaderStartMode::AttachedThenDetach;
    Settings.AttachedHoldDuration = 10.0f;
    HUD->SetTargetPresentation(Settings);
    HUD->SetMarkerAnimation(ETerTargetMarkerAnimation::CornerScan, Scan);
    HUD->UpdateMarker(Geometry, HUD->GetScanInnerEndTime() + 0.001f);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestFalse(TEXT("Corner scan detaches at dot arrival without scale hold"), HUD->IsInfoAttached());
    HUD->bInfoFallback = true;
    HUD->ClearLockOnTarget();
    TestFalse(TEXT("Clearing a target resets fallback placement"), HUD->bInfoFallback);
    HUD->SetLockOnTarget(Target);
    TestFalse(TEXT("Lock-on acquisition uses full animation"), HUD->bTargetChangeAnimation);
    UTerTargetInfoComponent* NextTarget = NewObject<UTerTargetInfoComponent>();
    HUD->SetLockOnTarget(NextTarget);
    TestTrue(TEXT("Changing target selects text and leader animation"),
        HUD->bTargetChangeAnimation);
    TestTrue(TEXT("Target change skips corner scan marker stages"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Settled);
    TestTrue(TEXT("Changed target leader can start immediately"), HUD->IsLeaderReady());
    TestEqual(TEXT("Target change restarts typography"), HUD->TextRevealElapsed, 0.0f);
    HUD->TextRevealElapsed = 0.1f;
    HUD->SetLockOnTarget(NextTarget);
    TestEqual(TEXT("Assigning the same target does not restart typography"),
        HUD->TextRevealElapsed, 0.1f);
    HUD->PlayLockOnAnimation();
    TestFalse(TEXT("Full replay restores on-off behavior"), HUD->bTargetChangeAnimation);
    TestTrue(TEXT("Full replay restarts corner scan"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Dot);
    return true;
}
#endif
