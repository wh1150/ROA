#include "Misc/AutomationTest.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "UI/TargetInfo/TerTargetCornerScanWidget.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Curves/CurveFloat.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "UObject/UnrealType.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTargetPresentationTest, "Ter.UI.TargetInfo.Presentation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTargetPresentationTest::RunTest(const FString& Parameters)
{
    FTerTargetCornerScanSettings Transform;
    Transform.StartScale = 2.0f;
    Transform.EndScale = 0.8f;
    Transform.StartRotation = -30.0f;
    Transform.EndRotation = 360.0f;
    Transform.GrowthCurve = NewObject<UCurveFloat>();
    Transform.GrowthCurve->FloatCurve.AddKey(0.0f, 0.25f);
    Transform.GrowthCurve->FloatCurve.AddKey(1.0f, 0.25f);
    Transform.RotationCurve = NewObject<UCurveFloat>();
    Transform.RotationCurve->FloatCurve.AddKey(0.0f, 0.75f);
    Transform.RotationCurve->FloatCurve.AddKey(1.0f, 0.75f);
    float Scale;
    float Rotation;
    Transform.EvaluateCornerTransform(0.0f, Scale, Rotation);
    TestEqual(TEXT("Blink preserves start scale"), Scale, 2.0f);
    TestEqual(TEXT("Blink preserves start rotation"), Rotation, -30.0f);
    Transform.EvaluateCornerTransform(Transform.GetCornerArrivalTime() - Transform.GrowDuration * 0.5f,
        Scale, Rotation);
    TestTrue(TEXT("Scale uses its own curve"), FMath::IsNearlyEqual(Scale, 1.7f));
    TestTrue(TEXT("Rotation uses its own curve"), FMath::IsNearlyEqual(Rotation, 262.5f));
    Transform.EvaluateCornerTransform(Transform.GetCornerArrivalTime() + 1.0f, Scale, Rotation);
    TestEqual(TEXT("Arrival uses configured end scale"), Scale, 0.8f);
    TestEqual(TEXT("Arrival preserves full turn rotation"), Rotation, 360.0f);

    UTerTargetInfoViewModel* Target = NewObject<UTerTargetInfoViewModel>();
    UTerArmorInfoWidget* HUD = NewObject<UTerArmorInfoWidget>();
    HUD->InfoKind = ETerTargetInfoKind::WholeTarget;
    HUD->TargetViewModel = Target;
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
    HUD->UpdateMarker(HUD->CornerScan.GetCornerArrivalTime());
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
    HUD->UpdateMarker(10.0f);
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

    // 상단 임시 고정은 설정 enum을 유지하며 내려오면 원래 배치로 보간 복귀한다.
    UTerArmorInfoWidget* AutoHUD = NewObject<UTerArmorInfoWidget>();
    AutoHUD->InfoKind = ETerTargetInfoKind::WholeTarget;
    AutoHUD->TargetViewModel = Target;
    AutoHUD->InfoPanel = NewObject<UVerticalBox>(AutoHUD);
    UTextBlock* AutoText = NewObject<UTextBlock>(AutoHUD);
    AutoText->SetText(FText::FromString(TEXT("Auto Target")));
    CastChecked<UVerticalBox>(AutoHUD->InfoPanel)->AddChildToVerticalBox(AutoText);
    const TSharedRef<SWidget> AutoPanel = AutoHUD->InfoPanel->TakeWidget();
    AutoHUD->InfoPanel->ForceLayoutPrepass();
    const ETerTargetHealthPlacement Placements[] = { ETerTargetHealthPlacement::LeaderLine,
        ETerTargetHealthPlacement::AboveTarget, ETerTargetHealthPlacement::ScreenTopCenter };
    for (ETerTargetHealthPlacement Placement : Placements)
    {
        AutoHUD->ResetMarkerAnimation();
        AutoHUD->MarkerPhase = ETerTargetMarkerPhase::Settled;
        AutoHUD->SetHealthBarPlacement(Placement);
        AutoHUD->ScreenBounds = FBox2D(FVector2D(100, 450), FVector2D(400, 650));
        AutoHUD->bHasInfoPosition = false;
        AutoHUD->UpdateInfoPlacement(Geometry, 10.0f);
        const FVector2D Original = AutoHUD->InfoPositionRatio * Geometry.GetLocalSize();
        AutoHUD->ScreenBounds = FBox2D(FVector2D(100, 100), FVector2D(400, 300));
        AutoHUD->UpdateInfoPlacement(Geometry, 0.0f);
        TestTrue(TEXT("Automatic pin preserves configured placement"),
            AutoHUD->HealthBarPlacement == Placement);
        TestTrue(TEXT("Upper fifteen percent uses fixed screen-top placement"),
            AutoHUD->IsHealthInfoFixed());
        TestTrue(TEXT("Zero delta preserves position on automatic pin"),
            (AutoHUD->InfoPositionRatio * Geometry.GetLocalSize()).Equals(Original, 0.01f));
        AutoHUD->UpdateInfoPlacement(Geometry, 0.05f);
        const FVector2D AutoGoal((1000.0 - AutoHUD->InfoPanel->GetDesiredSize().X) * 0.5,
            AutoHUD->HealthBarTopMargin);
        const FVector2D AutoStep = AutoHUD->InfoPositionRatio * Geometry.GetLocalSize();
        if (Placement != ETerTargetHealthPlacement::ScreenTopCenter)
        {
            TestTrue(TEXT("Automatic pin interpolates toward screen top"),
                FVector2D::Distance(AutoStep, AutoGoal) < FVector2D::Distance(Original, AutoGoal)
                && !AutoStep.Equals(AutoGoal, 0.01));
        }
        AutoHUD->UpdateInfoPlacement(Geometry, 10.0f);
        TestTrue(TEXT("Automatic pin reaches screen-top goal"),
            (AutoHUD->InfoPositionRatio * Geometry.GetLocalSize()).Equals(AutoGoal, 0.01f));
        AutoHUD->ScreenBounds = FBox2D(FVector2D(100, 450), FVector2D(400, 650));
        AutoHUD->UpdateInfoPlacement(Geometry, 0.0f);
        if (Placement != ETerTargetHealthPlacement::ScreenTopCenter)
        {
            TestTrue(TEXT("Returning target remains pinned before the minimum hold"),
                AutoHUD->bHealthAtScreenTop);
            AutoHUD->UpdateInfoPlacement(Geometry, 1.0f);
            TestTrue(TEXT("One second after arrival still holds screen top"),
                AutoHUD->bHealthAtScreenTop);
            TestTrue(TEXT("Hold keeps the panel at screen top"),
                (AutoHUD->InfoPositionRatio * Geometry.GetLocalSize()).Equals(AutoGoal, 0.01f));
            AutoHUD->UpdateHealthAutoPlacement(Geometry, 1.0f);
            AutoHUD->UpdateInfoPlacement(Geometry, 0.0f);
        }
        TestFalse(TEXT("Returning target releases automatic pin"), AutoHUD->bHealthAtScreenTop);
        TestTrue(TEXT("Return keeps original placement setting"),
            AutoHUD->HealthBarPlacement == Placement);
        TestTrue(TEXT("Return begins at the current position"),
            (AutoHUD->InfoPositionRatio * Geometry.GetLocalSize()).Equals(AutoGoal, 0.01f));
        AutoHUD->UpdateInfoPlacement(Geometry, 0.05f);
        const FVector2D ReturnStep = AutoHUD->InfoPositionRatio * Geometry.GetLocalSize();
        if (Placement != ETerTargetHealthPlacement::ScreenTopCenter)
        {
            TestTrue(TEXT("Return interpolates downward without snapping"),
                ReturnStep.Y > AutoGoal.Y && ReturnStep.Y < Original.Y);
        }
        AutoHUD->UpdateInfoPlacement(Geometry, 10.0f);
        if (Placement == ETerTargetHealthPlacement::LeaderLine)
        {
            TestFalse(TEXT("Leader placement resumes after temporary pin"),
                AutoHUD->IsHealthInfoFixed());
        }
        else
        {
            TestTrue(TEXT("Configured fixed placement resumes after temporary pin"),
                (AutoHUD->InfoPositionRatio * Geometry.GetLocalSize()).Equals(Original, 0.01f));
        }
    }
    // 이동 도중 타겟이 내려와도 이동 시간을 대기에 포함하지 않는다.
    AutoHUD->ResetMarkerAnimation();
    AutoHUD->MarkerPhase = ETerTargetMarkerPhase::Settled;
    AutoHUD->SetHealthBarPlacement(ETerTargetHealthPlacement::AboveTarget);
    AutoHUD->ScreenBounds = FBox2D(FVector2D(100, 100), FVector2D(400, 300));
    AutoHUD->InfoPositionRatio = FVector2D(0.1, 0.55);
    AutoHUD->bHasInfoPosition = true;
    AutoHUD->UpdateInfoPlacement(Geometry, 0.01f);
    TestTrue(TEXT("Travel does not start the minimum hold timer"),
        AutoHUD->HealthTopHoldElapsed < 0.0f);
    AutoHUD->ScreenBounds = FBox2D(FVector2D(100, 450), FVector2D(400, 650));
    AutoHUD->UpdateInfoPlacement(Geometry, 0.01f);
    TestTrue(TEXT("Early target descent does not cancel screen-top travel"),
        AutoHUD->bHealthAtScreenTop);
    AutoHUD->UpdateInfoPlacement(Geometry, 10.0f);
    TestEqual(TEXT("Arrival starts the hold at zero even after a long travel frame"),
        AutoHUD->HealthTopHoldElapsed, 0.0f);
    AutoHUD->UpdateInfoPlacement(Geometry, 1.0f);
    TestTrue(TEXT("Hold lasts at least one second after arrival"), AutoHUD->bHealthAtScreenTop);
    AutoHUD->UpdateInfoPlacement(Geometry, 1.0f);
    TestFalse(TEXT("Hold allows return at two seconds after arrival"), AutoHUD->bHealthAtScreenTop);
    const double Threshold = 800.0 * 0.15 + AutoHUD->InfoPanel->GetDesiredSize().Y
        + AutoHUD->HealthBarHeadGap;
    AutoHUD->ScreenBounds = FBox2D(FVector2D(100, Threshold), FVector2D(400, Threshold + 200));
    AutoHUD->UpdateInfoPlacement(Geometry, 10.0f);
    TestFalse(TEXT("Exactly fifteen percent stays in configured mode"),
        AutoHUD->bHealthAtScreenTop);
    AutoHUD->ScreenBounds.Min.Y -= 1.0;
    AutoHUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestTrue(TEXT("Above fifteen percent enters automatic pin"), AutoHUD->bHealthAtScreenTop);

    AutoHUD->SetTargetPresentation(Settings);
    AutoHUD->SetHealthBarPlacement(ETerTargetHealthPlacement::LeaderLine);
    AutoHUD->MarkerPhase = ETerTargetMarkerPhase::Hold;
    AutoHUD->MarkerExpansion = 1.0f;
    AutoHUD->ScreenBounds = FBox2D(FVector2D(100, 450), FVector2D(400, 650));
    AutoHUD->UpdateInfoPlacement(Geometry, 10.0f);
    const FVector2D AttachedGoal = AutoHUD->InfoPositionRatio * Geometry.GetLocalSize();
    AutoHUD->ScreenBounds = FBox2D(FVector2D(100, 100), FVector2D(400, 300));
    AutoHUD->UpdateInfoPlacement(Geometry, 10.0f);
    TestFalse(TEXT("Temporary pin releases marker attachment"), AutoHUD->IsInfoAttached());
    const FVector2D PinnedPosition = AutoHUD->InfoPositionRatio * Geometry.GetLocalSize();
    AutoHUD->ScreenBounds = FBox2D(FVector2D(100, 450), FVector2D(400, 650));
    AutoHUD->UpdateInfoPlacement(Geometry, 1.0f);
    TestFalse(TEXT("Marker attachment waits for the minimum screen-top hold"),
        AutoHUD->IsInfoAttached());
    AutoHUD->UpdateHealthAutoPlacement(Geometry, 1.0f);
    AutoHUD->UpdateInfoPlacement(Geometry, 0.05f);
    const FVector2D AttachedStep = AutoHUD->InfoPositionRatio * Geometry.GetLocalSize();
    TestTrue(TEXT("Marker attachment returns without snapping"), AutoHUD->IsInfoAttached()
        && AttachedStep.Y > PinnedPosition.Y && AttachedStep.Y < AttachedGoal.Y);
    AutoHUD->UpdateInfoPlacement(Geometry, 10.0f);
    TestTrue(TEXT("Marker attachment reaches its original goal"),
        (AutoHUD->InfoPositionRatio * Geometry.GetLocalSize()).Equals(AttachedGoal, 0.01f));
    AutoHUD->ResetMarkerAnimation();
    TestEqual(TEXT("New activation clears the screen-top hold clock"),
        AutoHUD->HealthTopHoldElapsed, -1.0f);

    // 타겟의 설정 변경은 아머의 독립 시간·설정과 기존 인스턴스를 유지한다.
    UTerArmorInfoWidget* Armor = NewObject<UTerArmorInfoWidget>();
    Armor->ParentHUD = HUD;
    Armor->TargetViewModel = Target;
    Armor->ScreenBounds = HUD->ScreenBounds;
    Armor->CornerScan.HoldDuration = 5.0f;
    Armor->MarkerThickness = 7.0f;
    Armor->TextRevealDuration = 1.7f;
    Armor->UpdateMarker(0.1f);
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
    HUD->UpdateMarker(Scan.CornerBlinkDuration * 0.5f);
    TestTrue(TEXT("Corner scan starts with corner blinking"), HUD->MarkerPhase == ETerTargetMarkerPhase::Dot);
    TestFalse(TEXT("Scan text waits for inner blink and fade"), HUD->IsScanInfoReady());
    TestFalse(TEXT("Leader waits while inner dots expand"), HUD->IsLeaderReady());
    HUD->UpdateMarker(HUD->GetScanInnerArrivalTime()
        - HUD->ScanElapsed + 0.001f);
    TestTrue(TEXT("Leader begins as soon as inner dots arrive"), HUD->IsLeaderReady());
    TestTrue(TEXT("Inner dots and leader follow outer corner arrival"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Hold);
    TestFalse(TEXT("Leader arrival does not reveal scan text early"), HUD->IsScanInfoReady());
    HUD->UpdateMarker(0.0f);
    TestTrue(TEXT("Armor gate opens when outer corners complete"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Hold);
    TestFalse(TEXT("Outer completion does not prematurely reveal scan text"), HUD->IsScanInfoReady());
    HUD->UpdateMarker(HUD->GetScanInnerEndTime() - HUD->ScanElapsed + 0.001f);
    TestTrue(TEXT("Scan text begins after inner fade completes"), HUD->IsScanInfoReady());
    HUD->UpdateMarker(HUD->GetScanEraseStartTime() - HUD->ScanElapsed + 0.001f);
    TestTrue(TEXT("Corner scan erases after hold"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Shrink);
    TestFalse(TEXT("Corner scan releases attached information on erase"), HUD->IsInfoAttached());
    TestTrue(TEXT("Leader endpoint begins moving inward during erase"),
        HUD->MarkerExpansion < 1.0f && HUD->MarkerExpansion > 0.0f);
    UTerTargetCornerScanWidget* MarkerView = NewObject<UTerTargetCornerScanWidget>();
    HUD->BindCornerScanMarker(MarkerView);
    UMaterialInterface* Background = NewObject<UMaterial>(GetTransientPackage(), TEXT("TEST_Background"));
    HUD->SetBackgroundMaterial(Background);
    TestEqual(TEXT("HUD appearance material reaches the separated marker"),
        MarkerView->BackgroundMaterial.Get(), Background);
    HUD->BindCornerScanMarker(nullptr);
    MarkerView->BackgroundMaterial = nullptr;
    HUD->BindCornerScanMarker(MarkerView);
    TestEqual(TEXT("Late marker binding also receives the HUD background"),
        MarkerView->BackgroundMaterial.Get(), Background);
    HUD->SetBackgroundMaterial(nullptr);
    TestNull(TEXT("Clearing the HUD material clears the marker background"),
        MarkerView->BackgroundMaterial.Get());
    HUD->bTargetInfoEnabled = true;
    HUD->UpdateCornerScanMarker(Geometry);
    TestTrue(TEXT("Separated marker receives the current visible scan frame"), MarkerView->bMarkerVisible);
    TestEqual(TEXT("Separated marker shares the host animation clock"),
        MarkerView->ScanElapsed, HUD->ScanElapsed);
    TestEqual(TEXT("Separated marker receives bounds in its own local space"),
        MarkerView->ScreenBounds.Min, FVector2D(MarkerView->GetCachedGeometry().AbsoluteToLocal(
            Geometry.LocalToAbsolute(HUD->ScreenBounds.Min))));
    TestEqual(TEXT("Separated marker receives independent host corner settings"),
        MarkerView->CornerScan.CornerLength, HUD->CornerScan.CornerLength);
    MarkerView->ScreenBounds = HUD->ScreenBounds;
    TestEqual(TEXT("Clockwise perimeter reaches upper-right corner"),
        MarkerView->GetMarkerPerimeterPoint(300.0, MarkerView->ScreenBounds), FVector2D(400.0, 300.0));
    TestEqual(TEXT("Clockwise perimeter wraps across upper-left corner"),
        MarkerView->GetMarkerPerimeterPoint(-10.0, MarkerView->ScreenBounds), FVector2D(100.0, 310.0));
    MarkerView->ScreenBounds = FBox2D(FVector2D::ZeroVector, FVector2D(200, 100));
    MarkerView->BackgroundPadding = FMargin(10, 20, 30, 40);
    MarkerView->MarkerExpansion = 1.0f;
    MarkerView->CornerPadding = FMargin(10, 20, 30, 40);
    const FBox2D CornerBounds = MarkerView->GetCornerBounds(2.0f);
    TestEqual(TEXT("Corner padding expands left/top with DPI"), CornerBounds.Min, FVector2D(-5, -10));
    TestEqual(TEXT("Corner padding expands right/bottom independently"), CornerBounds.Max, FVector2D(215, 120));
    TestEqual(TEXT("Corner padding preserves underlying render bounds"),
        MarkerView->ScreenBounds.Max, FVector2D(200, 100));
    MarkerView->MarkerExpansion = 0.0f;
    TestEqual(TEXT("Corner padding disappears at the end of convergence"),
        MarkerView->GetCornerBounds(2.0f).Min, MarkerView->ScreenBounds.Min);
    MarkerView->MarkerExpansion = 1.0f;
    MarkerView->CornerPadding = FMargin(-1000);
    TestFalse(TEXT("Excessive inward padding does not produce inverted corners"),
        MarkerView->GetCornerBounds(1.0f).bIsValid);
    MarkerView->CornerPadding = FMargin(0);
    MarkerView->CornerInsetRatio = FMargin(0.1f);
    TestTrue(TEXT("Ratio padding insets by ten percent of each render axis"),
        MarkerView->GetCornerBounds(2.0f).Min.Equals(FVector2D(20, 10), 0.001));
    TestTrue(TEXT("Ratio padding preserves the opposite ten-percent inset"),
        MarkerView->GetCornerBounds(2.0f).Max.Equals(FVector2D(180, 90), 0.001));
    TestTrue(TEXT("Ratio padding is independent of DPI"),
        MarkerView->GetCornerBounds(1.0f).Min.Equals(MarkerView->GetCornerBounds(2.0f).Min));
    MarkerView->CornerPadding = FMargin(10, 20, 30, 40);
    TestTrue(TEXT("Pixel and ratio padding combine without changing render bounds"),
        MarkerView->GetCornerBounds(2.0f).Min.Equals(FVector2D(15, 0), 0.001));
    MarkerView->CornerPadding = FMargin(0);
    MarkerView->CornerInsetRatio = FMargin(0.6f);
    TestFalse(TEXT("Overlapping ratio insets skip inverted corner geometry"),
        MarkerView->GetCornerBounds(1.0f).bIsValid);
    MarkerView->CornerInsetRatio = FMargin(0);
    FBox2D BackgroundBounds = MarkerView->GetBackgroundBounds(2.0f);
    TestEqual(TEXT("Background padding applies left/top pixels with DPI"),
        BackgroundBounds.Min, FVector2D(5, 10));
    TestEqual(TEXT("Background padding independently applies right/bottom"),
        BackgroundBounds.Max, FVector2D(185, 80));
    MarkerView->MarkerExpansion = 0.5f;
    BackgroundBounds = MarkerView->GetBackgroundBounds(2.0f);
    TestEqual(TEXT("Padded background converges toward the same marker center"),
        BackgroundBounds.Min, FVector2D(52.5, 30));
    MarkerView->BackgroundPadding = FMargin(1000);
    TestFalse(TEXT("Oversized padding skips background without inverted geometry"),
        MarkerView->GetBackgroundBounds(1.0f).bIsValid);
    MarkerView->ScreenBounds = HUD->ScreenBounds;
    UTerArmorInfoWidget* ScanArmor = NewObject<UTerArmorInfoWidget>();
    ScanArmor->ParentHUD = HUD;
    ScanArmor->TargetViewModel = Target;
    ScanArmor->ScreenBounds = HUD->ScreenBounds;
    ScanArmor->SetCornerScanSettings(Scan);
    ScanArmor->UpdateMarker(0.01f);
    TestTrue(TEXT("Armor clock stays independent while parent erases"),
        ScanArmor->MarkerPhase == ETerTargetMarkerPhase::Dot);
    HUD->UpdateMarker(10.0f);
    TestTrue(TEXT("All corner strokes eventually disappear"),
        HUD->MarkerPhase == ETerTargetMarkerPhase::Settled);
    HUD->UpdateCornerScanMarker(Geometry);
    TestFalse(TEXT("Separated background and marker stop after the scan settles"),
        MarkerView->bMarkerVisible);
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
    HUD->UpdateMarker(HUD->GetScanEraseStartTime()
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
    TestTrue(TEXT("Inner movement is independent and begins after outer arrival"),
        FMath::IsNearlyEqual(HUD->GetScanInnerArrivalTime(),
            Scan.GetCornerArrivalTime() + Scan.DotDuration + 10.0f));
    Settings.DisplayMode = ETerTargetInfoDisplayMode::LeaderLine;
    Settings.LeaderStart = ETerTargetLeaderStartMode::AttachedThenDetach;
    HUD->SetTargetPresentation(Settings);
    HUD->SetCornerScanSettings(Scan);
    HUD->UpdateMarker(HUD->GetScanInnerEndTime() + 0.001f);
    HUD->UpdateInfoPlacement(Geometry, 0.0f);
    TestFalse(TEXT("Corner scan detaches at dot arrival without an extra hold"), HUD->IsInfoAttached());
    HUD->bInfoFallback = true;
    HUD->ClearLockOnTarget();
    TestFalse(TEXT("Clearing a target resets fallback placement"), HUD->bInfoFallback);
    HUD->SetLockOnTarget(Target);
    TestFalse(TEXT("Lock-on acquisition uses full animation"), HUD->bTargetChangeAnimation);
    UTerTargetInfoViewModel* NextTarget = NewObject<UTerTargetInfoViewModel>();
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
    // 네 방향 모두 타겟 중앙 기준으로 배치하고 유효한 기존 높이는 유지한다.
    UTerArmorInfoWidget* Parent = NewObject<UTerArmorInfoWidget>();
    Parent->InfoKind = ETerTargetInfoKind::WholeTarget;
    Parent->TargetViewModel = Target;
    Parent->ScreenBounds = FBox2D(FVector2D(400, 250), FVector2D(600, 550));
    UTerArmorInfoWidget* Part = NewObject<UTerArmorInfoWidget>();
    Part->ParentHUD = Parent;
    Part->TargetViewModel = Target;
    Part->TopExcludedRatio = 0.0f;
    Part->BottomExcludedRatio = 0.0f;
    Part->MarkerPhase = ETerTargetMarkerPhase::Settled;
    Part->InfoPanel = NewObject<UVerticalBox>(Part);
    UTextBlock* PartText = NewObject<UTextBlock>(Part);
    PartText->SetText(FText::FromString(TEXT("Armor")));
    CastChecked<UVerticalBox>(Part->InfoPanel)->AddChildToVerticalBox(PartText);
    const TSharedRef<SWidget> PartPanel = Part->InfoPanel->TakeWidget();
    Part->InfoPanel->ForceLayoutPrepass();
    for (int32 Quadrant = 0; Quadrant < 4; ++Quadrant)
    {
        const bool bLeft = Quadrant % 2 == 0;
        const bool bAbove = Quadrant < 2;
        const FVector2D Center(bLeft ? 450 : 550, bAbove ? 300 : 500);
        Part->ScreenBounds = FBox2D(Center - FVector2D(10), Center + FVector2D(10));
        Part->bHasInfoPosition = false;
        Part->UpdateInfoPlacement(Geometry, 10.0f);
        const FVector2D First = Part->InfoPositionRatio * Geometry.GetLocalSize();
        TestTrue(TEXT("Armor chooses its own horizontal quadrant"), bLeft
            ? First.X + Part->InfoPanel->GetDesiredSize().X < 500.0 : First.X > 500.0);
        TestTrue(TEXT("Armor chooses its own vertical quadrant"), bAbove
            ? First.Y < 400.0 : First.Y > 400.0);
        Part->ScreenBounds = FBox2D(Part->ScreenBounds.Min + FVector2D(1, 2),
            Part->ScreenBounds.Max + FVector2D(1, 2));
        Part->UpdateInfoPlacement(Geometry, 0.1f);
        TestTrue(TEXT("Small armor motion keeps a clear panel stable"),
            (Part->InfoPositionRatio * Geometry.GetLocalSize()).Equals(First, 0.01f));
    }
    AutoHUD->ResetMarkerAnimation();
    AutoHUD->MarkerPhase = ETerTargetMarkerPhase::Settled;
    AutoHUD->SetHealthBarPlacement(ETerTargetHealthPlacement::AboveTarget);
    AutoHUD->HealthSafeAreaInsets = FMargin(0.2f, 0.15f, 0.1f, 0.1f);
    AutoHUD->ScreenBounds = FBox2D(FVector2D(0, 400), FVector2D(100, 500));
    AutoHUD->UpdateInfoPlacement(Geometry, 10.0f);
    TestTrue(TEXT("Left safe-area violation enters screen top"), AutoHUD->bHealthAtScreenTop);
    TestTrue(TEXT("Safe-area fallback shares configured screen-top goal"),
        (AutoHUD->InfoPositionRatio * Geometry.GetLocalSize()).Equals(
            AutoHUD->GetHealthScreenTopPosition(Geometry), 0.01f));

    // 패널이 화면 안에 있어도 렌더박스 일부가 화면 밖이면 같은 고정 위치를 사용한다.
    const FBox2D OutsideBounds[] = {
        FBox2D(FVector2D(-10, 350), FVector2D(400, 600)),
        FBox2D(FVector2D(600, 350), FVector2D(1010, 600)),
        FBox2D(FVector2D(300, -10), FVector2D(600, 400)),
        FBox2D(FVector2D(300, 350), FVector2D(600, 810)),
        FBox2D(ForceInit) };
    for (const FBox2D& Outside : OutsideBounds)
    {
        AutoHUD->ResetMarkerAnimation();
        AutoHUD->MarkerPhase = ETerTargetMarkerPhase::Settled;
        AutoHUD->HealthSafeAreaInsets = FMargin(0.0f);
        AutoHUD->SetHealthBarPlacement(ETerTargetHealthPlacement::AboveTarget);
        AutoHUD->ScreenBounds = Outside;
        AutoHUD->UpdateInfoPlacement(Geometry, 10.0f);
        TestTrue(TEXT("Offscreen or unprojectable render bounds pin health"),
            AutoHUD->bHealthAtScreenTop);
        TestTrue(TEXT("Render bounds fallback reuses screen-top destination"),
            (AutoHUD->InfoPositionRatio * Geometry.GetLocalSize()).Equals(
                AutoHUD->GetHealthScreenTopPosition(Geometry), 0.01f));
    }
    AutoHUD->ResetMarkerAnimation();
    Settings.DisplayMode = ETerTargetInfoDisplayMode::MarkerBox;
    AutoHUD->SetTargetPresentation(Settings);
    AutoHUD->SetHealthBarPlacement(ETerTargetHealthPlacement::ScreenTopCenter);
    AutoHUD->MarkerPhase = ETerTargetMarkerPhase::RoundedSquare;
    AutoHUD->MarkerExpansion = 1.0f;
    AutoHUD->HealthSafeAreaInsets = FMargin(0.0f, 0.15f, 0.0f, 0.0f);
    AutoHUD->ScreenBounds = FBox2D(FVector2D(300, 100), FVector2D(600, 500));
    AutoHUD->UpdateInfoPlacement(Geometry, 10.0f);
    TestTrue(TEXT("Configured screen top still checks attached panel safe area"),
        AutoHUD->bHealthAtScreenTop);
    TestFalse(TEXT("Unsafe attached panel detaches before marker shrink"), AutoHUD->IsInfoAttached());
    return true;
}
#endif
