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

    // 부착 패널은 외부 코너의 좌상단 선에 정렬하고 내부 패딩만 적용한다.
    FTerTargetInfoPresentation Settings;
    Settings.DisplayMode = ETerTargetInfoDisplayMode::MarkerBox;
    Settings.AttachedBorderPadding = 12.0f;
    HUD->SetTargetPresentation(Settings);
    HUD->UpdateMarker(Geometry, HUD->CornerScan.DotDuration + HUD->CornerScan.GrowDuration);
    TestTrue(TEXT("Corner scan attaches marker-box information during hold"), HUD->IsInfoAttached());
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    const FVector2D PanelSize = HUD->InfoPanel->GetDesiredSize();
    const FVector2D Position = HUD->InfoPositionRatio * Geometry.GetLocalSize();
    TestEqual(TEXT("Attached border aligns with marker left edge"),
        Position.X - Settings.AttachedBorderPadding, 100.0);
    TestEqual(TEXT("Attached border aligns with marker top edge"),
        Position.Y + PanelSize.Y + Settings.AttachedBorderPadding, 300.0);
    HUD->UpdateInfoReveal(0.0f);
    TestEqual(TEXT("Attached panel has a border"), HUD->GetInfoBorderAlpha(), 1.0f);

    // 소멸 시작 후 이름·체력 패널은 선택한 목적지로 이동한다.
    HUD->SetHealthBarPlacement(ETerTargetHealthPlacement::ScreenTopCenter);
    TestFalse(TEXT("Fixed health waits for corner erase"), HUD->IsHealthInfoFixed());
    HUD->UpdateMarker(Geometry, 10.0f);
    TestFalse(TEXT("Erased corners release attachment"), HUD->IsInfoAttached());
    TestTrue(TEXT("Erased corners enable fixed health placement"), HUD->IsHealthInfoFixed());
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestEqual(TEXT("Zero delta preserves attached position during fixed-placement transition"),
        FVector2D(HUD->InfoPositionRatio * Geometry.GetLocalSize()), Position);
    const FVector2D TopGoal((1000.0 - PanelSize.X) * 0.5, HUD->HealthBarTopMargin);
    HUD->UpdateInfoPlacement(Geometry, 0.05f);
    const FVector2D TopStep = HUD->InfoPositionRatio * Geometry.GetLocalSize();
    TestTrue(TEXT("Screen-top transition moves toward goal without snapping"),
        FVector2D::Distance(TopStep, TopGoal) < FVector2D::Distance(Position, TopGoal)
        && !TopStep.Equals(TopGoal, 0.01));
    HUD->UpdateInfoPlacement(Geometry, 10.0f);
    TestEqual(TEXT("Health panel centers at screen top"),
        FVector2D(HUD->InfoPositionRatio * Geometry.GetLocalSize()),
        FVector2D((1000.0 - PanelSize.X) * 0.5, HUD->HealthBarTopMargin));
    HUD->SetHealthBarPlacement(ETerTargetHealthPlacement::AboveTarget);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestEqual(TEXT("Placement setter preserves current position"),
        FVector2D(HUD->InfoPositionRatio * Geometry.GetLocalSize()), TopGoal);
    HUD->UpdateInfoPlacement(Geometry, 10.0f);
    TestEqual(TEXT("Health panel follows target head"),
        FVector2D(HUD->InfoPositionRatio * Geometry.GetLocalSize()),
        FVector2D(250.0 - PanelSize.X * 0.5, 300.0 - PanelSize.Y - HUD->HealthBarHeadGap));
    const FVector2D HeadPosition = HUD->InfoPositionRatio * Geometry.GetLocalSize();
    HUD->ScreenBounds.Min.X += 100.0;
    HUD->ScreenBounds.Max.X += 100.0;
    HUD->UpdateInfoPlacement(Geometry, 0.05f);
    const FVector2D HeadStep = HUD->InfoPositionRatio * Geometry.GetLocalSize();
    TestTrue(TEXT("Above-target panel interpolates when target moves"),
        HeadStep.X > HeadPosition.X && HeadStep.X < HeadPosition.X + 100.0);
    HUD->ScreenBounds = FBox2D(FVector2D(100, 300), FVector2D(400, 500));
    HUD->UpdateInfoPlacement(Geometry, 10.0f);
    HUD->bHasInfoPosition = false;
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestTrue(TEXT("First fixed placement initializes directly at its destination"),
        FVector2D(HUD->InfoPositionRatio * Geometry.GetLocalSize()).Equals(HeadPosition, 0.01));
    HUD->SetHealthBarPlacement(ETerTargetHealthPlacement::LeaderLine);
    TestFalse(TEXT("Leader placement is not fixed"), HUD->IsHealthInfoFixed());

    // 타겟의 설정 변경은 아머의 독립 시간·설정과 기존 인스턴스를 유지한다.
    UTerArmorInfoWidget* Armor = NewObject<UTerArmorInfoWidget>();
    Armor->ParentHUD = HUD;
    Armor->LockOnTarget = Target;
    Armor->ScreenBounds = HUD->ScreenBounds;
    Armor->CornerScan.HoldDuration = 5.0f;
    Armor->MarkerThickness = 7.0f;
    Armor->TextRevealDuration = 1.7f;
    Armor->UpdateMarker(Geometry, 0.1f);
    HUD->ArmorWidgets.Add(Armor);
    const float ArmorTime = Armor->ScanElapsed;
    HUD->SetCornerScanSettings(FTerTargetCornerScanSettings());
    TestEqual(TEXT("Target setting keeps armor instances"), HUD->ArmorWidgets.Num(), 1);
    TestEqual(TEXT("Target setting keeps armor clock"), Armor->ScanElapsed, ArmorTime);
    TestEqual(TEXT("Armor hold stays independent"), Armor->CornerScan.HoldDuration, 5.0f);
    TestEqual(TEXT("Armor thickness stays independent"), Armor->MarkerThickness, 7.0f);
    TestEqual(TEXT("Armor text duration stays independent"), Armor->TextRevealDuration, 1.7f);

    FTerTargetCornerScanSettings Scan;
    HUD->SetTargetPresentation(Settings);
    HUD->SetCornerScanSettings(Scan);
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
    TestTrue(TEXT("Corner scan erases after hold"),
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
    ScanArmor->SetCornerScanSettings(Scan);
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
    HUD->SetCornerScanSettings(Scan);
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
    HUD->SetCornerScanSettings(Scan);
    TestTrue(TEXT("Inner arrival is clamped before outer completion"),
        HUD->GetScanInnerEndTime() < Scan.DotDuration + Scan.GrowDuration);
    Settings.DisplayMode = ETerTargetInfoDisplayMode::LeaderLine;
    Settings.LeaderStart = ETerTargetLeaderStartMode::AttachedThenDetach;
    HUD->SetTargetPresentation(Settings);
    HUD->SetCornerScanSettings(Scan);
    HUD->UpdateMarker(Geometry, HUD->GetScanInnerEndTime() + 0.001f);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestFalse(TEXT("Corner scan detaches at dot arrival without an extra hold"), HUD->IsInfoAttached());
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
