#include "Misc/AutomationTest.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "UI/TargetInfo/TerTargetInfoProfile.h"
#include "Blueprint/WidgetTree.h"
#include "Boss/TerBossArmorComponent.h"
#include "Components/HorizontalBox.h"
#include "Components/DynamicEntryBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Spacer.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Curves/CurveFloat.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTargetArmorDockingTest, "Ter.UI.TargetInfo.ArmorDocking",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTargetArmorDockingTest::RunTest(const FString& Parameters)
{
    UTerArmorInfoWidget* Parent = NewObject<UTerArmorInfoWidget>();
    Parent->InfoKind = ETerTargetInfoKind::WholeTarget;
    Parent->InfoPanel = NewObject<UVerticalBox>(Parent);
    const TSharedRef<SWidget> ParentPanel = Parent->InfoPanel->TakeWidget();
    Parent->InfoPositionRatio = FVector2D(0.4, 0.4);
    UTerArmorInfoWidget* Armor = NewObject<UTerArmorInfoWidget>();
    Armor->ParentHUD = Parent;
    Armor->WidgetTree = NewObject<UWidgetTree>(Armor);
    UVerticalBox* Content = Armor->WidgetTree->ConstructWidget<UVerticalBox>();
    UOverlay* Root = Armor->WidgetTree->ConstructWidget<UOverlay>();
    Armor->WidgetTree->RootWidget = Root;
    Root->AddChildToOverlay(Content)->SetPadding(FMargin(2, 3, 4, 5));
    Armor->InfoPanel = Content;
    Armor->ArmorName = Armor->WidgetTree->ConstructWidget<UTextBlock>();
    Armor->ArmorName->SetText(FText::FromString(TEXT("Left Arm")));
    Armor->ShieldEntries = Armor->WidgetTree->ConstructWidget<UDynamicEntryBox>();
    UVerticalBoxSlot* NameSlot = Content->AddChildToVerticalBox(Armor->ArmorName);
    NameSlot->SetPadding(FMargin(3, 4, 5, 6));
    Content->AddChildToVerticalBox(Armor->ShieldEntries);
    USpacer* Spacer = Armor->WidgetTree->ConstructWidget<USpacer>();
    Content->AddChildToVerticalBox(Spacer);
    UUserWidget* Horizontal = NewObject<UTerArmorInfoWidget>(Armor);
    Horizontal->WidgetTree = NewObject<UWidgetTree>(Horizontal);
    UHorizontalBox* HorizontalPanel = Horizontal->WidgetTree->ConstructWidget<UHorizontalBox>();
    Horizontal->WidgetTree->RootWidget = HorizontalPanel;
    UTextBlock* HorizontalName = Horizontal->WidgetTree->ConstructWidget<UTextBlock>(
        UTextBlock::StaticClass(), TEXT("ArmorName"));
    UDynamicEntryBox* HorizontalEntries = Horizontal->WidgetTree->ConstructWidget<UDynamicEntryBox>(
        UDynamicEntryBox::StaticClass(), TEXT("ShieldEntries"));
    HorizontalPanel->AddChildToHorizontalBox(HorizontalName);
    HorizontalPanel->AddChildToHorizontalBox(HorizontalEntries);
    Root->AddChildToOverlay(Horizontal);
    const TSharedRef<SWidget> HorizontalSlate = Horizontal->TakeWidget();
    Horizontal->SetVisibility(ESlateVisibility::Collapsed);
    Armor->HorizontalLayout = Horizontal;
    Armor->VerticalInfoPanel = Content;
    Armor->VerticalArmorName = Armor->ArmorName;
    Armor->VerticalShieldEntries = Armor->ShieldEntries;
    Armor->HorizontalArmorName = HorizontalName;
    Armor->HorizontalShieldEntries = HorizontalEntries;
    const TSharedRef<SWidget> Panel = Content->TakeWidget();
    Content->ForceLayoutPrepass();
    Parent->ArmorWidgets.Add(Armor);
    Parent->MarkerPhase = ETerTargetMarkerPhase::Settled;
    Armor->MarkerPhase = ETerTargetMarkerPhase::Settled;
    Armor->InfoPositionRatio = FVector2D(0.1, 0.6);
    Armor->LeaderAlpha = 1.0f;
    Armor->bTextRevealStarted = true;
    Armor->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Complete;
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1000, 800),
        FSlateLayoutTransform(1.0f));

    // 파츠 아머 패널: 본에서 3D 꺾임점 방향으로 뻗은 리드라인이 연결선 높이에서 꺾여 패널로 들어간다.
    FTerTargetInfoScanSequence Sequence;
    Sequence.ArmorLeaderGap = 16.0f;
    const auto IsOnRay = [](const FVector2D& Origin, const FVector2D& Direction, const FVector2D& Point)
    {
        const FVector2D Offset = Point - Origin;
        return FMath::Abs(Offset.X * Direction.Y - Offset.Y * Direction.X) < 0.05
            && FVector2D::DotProduct(Offset, Direction) > 0.0;
    };
    Parent->ScreenBounds = FBox2D(FVector2D(400.0, 250.0), FVector2D(600.0, 450.0));
    Parent->OrderedArmorScratch = { Armor };
    Armor->ArmorLeaderAnchor = FVector2D(570.0, 300.0);
    Armor->ArmorLeaderClipBounds = FBox2D(FVector2D(540.0, 280.0), FVector2D(590.0, 330.0));
    Armor->ArmorLeaderDirection = FVector2D(1.0, -1.0).GetSafeNormal();
    Armor->ArmorLeaderElbowDistance = 90.0;
    const FVector2D ArmorPanelSize = Armor->InfoPanel->GetDesiredSize();
    TestTrue(TEXT("Armor panel has a measurable size"), !ArmorPanelSize.IsNearlyZero());
    Parent->UpdateArmorLeaderLayout(Geometry, Sequence);
    TestTrue(TEXT("Part gets a slot"), Armor->ArmorLeaderGoal.IsSet());
    TestEqual(TEXT("Part follows its 3D leader direction to the right"), int32(Armor->ArmorLeaderSide), 1);
    if (Armor->ArmorLeaderGoal.IsSet())
    {
        const FVector2D Slot = Armor->ArmorLeaderGoal.GetValue();
        TestTrue(TEXT("Panel stays on screen"), Slot.X + ArmorPanelSize.X <= 1000.0 && Slot.Y >= 0.0);
        FVector2D RouteStart, RouteBend, RouteEnd, RouteConnection;
        Armor->BuildArmorLeaderRoute(Slot, ArmorPanelSize, RouteStart, RouteBend, RouteEnd, RouteConnection);
        TestTrue(TEXT("Leader bends along its 3D direction"),
            IsOnRay(FVector2D(570.0, 300.0), Armor->ArmorLeaderDirection, RouteBend));
        TestTrue(TEXT("Visible leader starts on its corner scan boundary"),
            IsOnRay(FVector2D(570.0, 300.0), Armor->ArmorLeaderDirection, RouteStart)
            && (FMath::IsNearlyEqual(RouteStart.X, 590.0, 0.01) || FMath::IsNearlyEqual(RouteStart.Y, 280.0, 0.01)));
        TestTrue(TEXT("Bend lies outside the corner scan with a visible first segment"),
            FVector2D::Distance(RouteStart, RouteBend) >= Sequence.ArmorLeaderMinLength - 0.6);
        TestTrue(TEXT("Shelf enters the panel without folding back"),
            FMath::IsNearlyEqual(RouteBend.Y, RouteConnection.Y, 0.01)
            && RouteBend.X <= RouteConnection.X + 0.01 && RouteConnection.X < RouteEnd.X);
    }

    // 같은 쪽 여러 파츠: 겹침 없음, 각 선은 자기 3D 방향 유지, 교차 없음.
    {
        TArray<UTerArmorInfoWidget*> Parts = { Armor };
        TArray<TSharedRef<SWidget>> ExtraSlate;
        for (int32 Extra = 0; Extra < 2; ++Extra)
        {
            UTerArmorInfoWidget* Part = NewObject<UTerArmorInfoWidget>();
            Part->ParentHUD = Parent;
            USizeBox* PartPanel = NewObject<USizeBox>(Part);
            PartPanel->SetWidthOverride(ArmorPanelSize.X);
            PartPanel->SetHeightOverride(ArmorPanelSize.Y);
            ExtraSlate.Add(PartPanel->TakeWidget());
            PartPanel->ForceLayoutPrepass();
            Part->InfoPanel = PartPanel;
            Part->ArmorIndex = Extra + 1;
            Parts.Add(Part);
        }
        // 세 꺾임점 높이가 몰려 있어 행이 밀려나야 하는 상황.
        Parent->ScreenBounds = FBox2D(FVector2D(300.0, 250.0), FVector2D(600.0, 450.0));
        const FVector2D Anchors[] = { FVector2D(560.0, 340.0), FVector2D(520.0, 350.0), FVector2D(580.0, 360.0) };
        // 3D 꺾임점은 몸체 중심에서 방사형으로 나가므로, 화면에서도 한 점에서 퍼지는 방향을 쓴다.
        const FVector2D RadialOrigin(450.0, 380.0);
        const FVector2D Directions[] = { Anchors[0] - RadialOrigin, Anchors[1] - RadialOrigin, Anchors[2] - RadialOrigin };
        Parent->OrderedArmorScratch.Reset();
        for (int32 Index = 0; Index < Parts.Num(); ++Index)
        {
            Parts[Index]->ArmorLeaderAnchor = Anchors[Index];
            Parts[Index]->ArmorLeaderClipBounds = FBox2D(Anchors[Index] - FVector2D(8.0), Anchors[Index] + FVector2D(8.0));
            Parts[Index]->ArmorLeaderDirection = Directions[Index].GetSafeNormal();
            Parts[Index]->ArmorLeaderElbowDistance = 60.0;
            Parts[Index]->ArmorLeaderSide = 0;
            Parts[Index]->ArmorLeaderRank = INDEX_NONE;
            Parent->OrderedArmorScratch.Add(Parts[Index]);
        }
        Parent->bArmorOrderUpdated = true;
        Parent->UpdateArmorLeaderLayout(Geometry, Sequence);
        Parent->bArmorOrderUpdated = false;
        bool bAllPlaced = true;
        for (const UTerArmorInfoWidget* Part : Parts) bAllPlaced &= Part->ArmorLeaderGoal.IsSet();
        TestTrue(TEXT("All crowded parts get a slot"), bAllPlaced);
        if (bAllPlaced)
        {
            FVector2D Starts[3], Bends[3], Ends[3], Connections[3];
            for (int32 Index = 0; Index < 3; ++Index)
            {
                Parts[Index]->BuildArmorLeaderRoute(Parts[Index]->ArmorLeaderGoal.GetValue(), ArmorPanelSize,
                    Starts[Index], Bends[Index], Ends[Index], Connections[Index]);
                TestTrue(TEXT("Each leader keeps its 3D direction"),
                    IsOnRay(Anchors[Index], Parts[Index]->ArmorLeaderDirection, Bends[Index]));
                TestTrue(TEXT("Each leader shelf goes outward into its panel"),
                    Bends[Index].X <= Connections[Index].X + 0.01);
                for (int32 Other = Index + 1; Other < 3; ++Other)
                {
                    const FBox2D A(Parts[Index]->ArmorLeaderGoal.GetValue(), Parts[Index]->ArmorLeaderGoal.GetValue() + ArmorPanelSize);
                    const FBox2D B(Parts[Other]->ArmorLeaderGoal.GetValue(), Parts[Other]->ArmorLeaderGoal.GetValue() + ArmorPanelSize);
                    TestFalse(TEXT("Panels never overlap"), A.Intersect(B));
                }
            }
            bool bCrossing = false;
            for (int32 A = 0; A < 3; ++A)
            {
                for (int32 B = A + 1; B < 3; ++B)
                {
                    bCrossing |= TerTargetArmorLayout::SegmentsIntersect(Starts[A], Bends[A], Starts[B], Bends[B])
                        || TerTargetArmorLayout::SegmentsIntersect(Starts[A], Bends[A], Bends[B], Connections[B])
                        || TerTargetArmorLayout::SegmentsIntersect(Bends[A], Connections[A], Starts[B], Bends[B]);
                }
            }
            TestFalse(TEXT("Leaders never cross"), bCrossing);
        }
        for (UTerArmorInfoWidget* Part : Parts)
        {
            if (Part == Armor) continue;
            Part->ArmorLeaderAnchor.Reset();
        }
        Parent->OrderedArmorScratch = { Armor };
        Armor->ArmorLeaderAnchor = FVector2D(570.0, 300.0);
        Armor->ArmorLeaderClipBounds = FBox2D(FVector2D(540.0, 280.0), FVector2D(590.0, 330.0));
        Armor->ArmorLeaderDirection = FVector2D(1.0, -1.0).GetSafeNormal();
        Armor->ArmorLeaderElbowDistance = 90.0;
        Armor->ArmorLeaderRank = INDEX_NONE;
    }

    // 몸체가 화면을 덮어도 패널은 화면 안에 보이게 남는다.
    Parent->ScreenBounds = FBox2D(FVector2D(-100.0, -100.0), FVector2D(1100.0, 900.0));
    Parent->UpdateArmorLeaderLayout(Geometry, Sequence);
    TestTrue(TEXT("Close-up keeps a visible slot"), Armor->ArmorLeaderGoal.IsSet()
        && Armor->ArmorLeaderGoal->X + ArmorPanelSize.X <= 1000.0 - 16.0 + 0.01
        && Armor->ArmorLeaderGoal->X >= 590.0);

    // 화면 안에 자리가 없으면 체력 패널 아래로 합류한다.
    Armor->ArmorLeaderAnchor = FVector2D(940.0, 300.0);
    Armor->ArmorLeaderClipBounds = FBox2D(FVector2D(900.0, 280.0), FVector2D(990.0, 330.0));
    Armor->ArmorLeaderDirection = FVector2D(1.0, -0.2).GetSafeNormal();
    Parent->UpdateArmorLeaderLayout(Geometry, Sequence);
    TestFalse(TEXT("No room on screen falls back to docking"), Armor->ArmorLeaderGoal.IsSet());
    Armor->ArmorLeaderAnchor.Reset();
    Armor->ArmorLeaderClipBounds.Init();
    Armor->ArmorLeaderDirection = FVector2D::ZeroVector;
    Armor->ArmorLeaderSide = 0;
    Parent->OrderedArmorScratch.Reset();
    Parent->ScreenBounds = FBox2D(FVector2D(400.0, 250.0), FVector2D(600.0, 450.0));

    // 기본 모드는 원래 배치를 유지하며, 선택한 모드만 대기 후 합류한다.
    Armor->UpdateArmorDocking(Geometry, 10.0f);
    TestTrue(TEXT("Default keeps leader layout"),
        Armor->ArmorDockPhase == UTerTargetInfoWidget::EArmorDockPhase::Leader);
    Armor->ArmorEndMode = ETerArmorInfoEndMode::DockBelowHealth;
    Armor->ArmorLeaderHoldDuration = 1.0f;
    Armor->UpdateArmorDocking(Geometry, 0.5f);
    TestEqual(TEXT("Hold preserves original children"), Content->GetChildrenCount(), 3);
    Armor->UpdateArmorDocking(Geometry, 0.5f);
    TestEqual(TEXT("Dock never reparents vertical children"), Content->GetChildrenCount(), 3);
    TestTrue(TEXT("Dock uses preauthored horizontal widget"), Armor->InfoPanel == Horizontal);
    TestTrue(TEXT("Vertical panel remains in its original parent"), Content->GetParent() == Root);
    TestTrue(TEXT("Horizontal panel remains in its original parent"), Horizontal->GetParent() == Root);
    TestTrue(TEXT("Horizontal name is bound"), Armor->ArmorName == HorizontalName);
    TestTrue(TEXT("Horizontal entries are bound"), Armor->ShieldEntries == HorizontalEntries);

    UCurveFloat* Curve = NewObject<UCurveFloat>();
    Curve->FloatCurve.AddKey(0.0f, 0.0f);
    Curve->FloatCurve.AddKey(0.5f, 0.2f);
    Curve->FloatCurve.AddKey(1.0f, 1.0f);
    Armor->ArmorDockMoveCurve = Curve;
    Armor->ArmorDockMoveDuration = 1.0f;
    const FVector2D Start = Armor->ArmorDockStartRatio * Geometry.GetLocalSize();
    const FVector2D Goal = Parent->GetArmorDockGoal(Armor, Geometry);
    Armor->UpdateArmorDockPlacement(Geometry, 0.5f);
    TestTrue(TEXT("Movement samples the selected curve"),
        (Armor->InfoPositionRatio * Geometry.GetLocalSize()).Equals(
            FMath::Lerp(Start, Goal, 0.2f), 0.01f));
    Armor->UpdateArmorDockPlacement(Geometry, 0.5f);
    TestTrue(TEXT("Movement finishes docked"),
        Armor->ArmorDockPhase == UTerTargetInfoWidget::EArmorDockPhase::Docked);
    Parent->InfoPositionRatio.X += 0.1;
    Armor->UpdateArmorDockPlacement(Geometry, 0.0f);
    TestTrue(TEXT("Docked row follows health panel"),
        (Armor->InfoPositionRatio * Geometry.GetLocalSize()).Equals(
            Parent->GetArmorDockGoal(Armor, Geometry), 0.01f));
    Parent->UpdateHealthDocking(Geometry, 1.0f);
    TestTrue(TEXT("Docked rows reserve space above the target"), Parent->HealthDockLift > 0.0f);

    // 재표시 시 Designer의 자식 순서와 슬롯 패딩까지 복원한다.
    Armor->ResetArmorDocking();
    TestEqual(TEXT("Original children restored"), Content->GetChildrenCount(), 3);
    TestTrue(TEXT("Original spacer restored"), Content->GetChildAt(2) == Spacer);
    TestEqual(TEXT("Original name padding restored"),
        CastChecked<UVerticalBoxSlot>(Armor->ArmorName->Slot)->GetPadding(), FMargin(3, 4, 5, 6));
    Parent->UpdateHealthDocking(Geometry, 1.0f);
    TestEqual(TEXT("Health lift clears when no rows are docked"), Parent->HealthDockLift, 0.0f);

    // 실제 WBP도 미리 배치한 패널만 선택하고 트리의 부모 관계를 바꾸지 않는다.
    UClass* DesignedClass = LoadClass<UTerArmorInfoWidget>(nullptr,
        TEXT("/Game/Ter/UI/Hud/TargetInfo/WBP_ArmorInfoLayout.WBP_ArmorInfoLayout_C"));
    if (!TestNotNull(TEXT("User armor WBP loads"), DesignedClass)) return false;
    UTerArmorInfoWidget* Designed = NewObject<UTerArmorInfoWidget>(GetTransientPackage(), DesignedClass);
    TestTrue(TEXT("User armor WBP initializes"), Designed->Initialize());
    Designed->GaugeDisplay = ETerArmorGaugeDisplay::Icons;
    Designed->ArmorPerCell = 100.0f;
    Designed->BindArmorLayouts(
        Cast<UUserWidget>(Designed->GetWidgetFromName(TEXT("WBP_ArmorInfoVerWidget"))),
        Cast<UUserWidget>(Designed->GetWidgetFromName(TEXT("WBP_ArmorInfoHorWidget"))));
    TestNotNull(TEXT("WBP binds authored shield entries"), Designed->ShieldEntries.Get());
    if (!TestNotNull(TEXT("WBP binds authored horizontal layout"), Designed->HorizontalLayout.Get()))
    {
        return false;
    }
    UPanelWidget* OriginalParent = Designed->HorizontalLayout->GetParent();
    UWidget* Vertical = Designed->InfoPanel;
    Designed->ViewModel = NewObject<UTerArmorInfoViewModel>(Designed);
    Designed->GaugeFillDuration = 0.0f;
    Designed->ViewModel->DisplayName = FText::FromString(TEXT("Left Arm"));
    FBossArmorEntryState InitialGauge;
    InitialGauge.CurrentArmor = InitialGauge.MaxArmor = 100.0f;
    Designed->ViewModel->SetArmorData(InitialGauge);
    Designed->SetInfoText(Designed->ArmorName, Designed->ViewModel->DisplayName, 0);
    const int32 Seed = Designed->TextLines[0].RevealSeed;
    Designed->TextRevealElapsed = 0.4f;
    TestTrue(TEXT("Authored horizontal layout activates"), Designed->SetCompactLayout(true));
    TestTrue(TEXT("Switching keeps horizontal widget parent"),
        Designed->HorizontalLayout->GetParent() == OriginalParent);
    TestTrue(TEXT("Active panel is the authored horizontal widget"),
        Designed->InfoPanel == Designed->HorizontalLayout);
    TestEqual(TEXT("Text seed survives switching"), Designed->TextLines[0].RevealSeed, Seed);
    TestEqual(TEXT("Text clock survives switching"), Designed->TextRevealElapsed, 0.4f);
    if (TestEqual(TEXT("Native manager creates one BP gauge entry"), Designed->GaugeVisuals.Num(), 1))
    {
        TestEqual(TEXT("Gauge receives the full cell ratio"), Designed->GaugeVisuals[0].FillRatio, 1.0f);
        UImage* GaugeImage = Cast<UImage>(
            Designed->GaugeVisuals[0].Widget->GetWidgetFromName(TEXT("ShieldImage")));
        if (TestNotNull(TEXT("Designer gauge image exists"), GaugeImage))
        {
            TestNotNull(TEXT("Designer brush supplies the BP dynamic material"),
                GaugeImage->GetBrush().GetResourceObject());
            // 이 테스트는 Slate를 만들지 않으므로 BP에 저장된 표시 설정을 검사한다.
            TestTrue(TEXT("Designer icon is configured visible"),
                GaugeImage->GetVisibility() != ESlateVisibility::Hidden
                && GaugeImage->GetVisibility() != ESlateVisibility::Collapsed);
            USizeBox* Size = Cast<USizeBox>(GaugeImage->GetParent());
            if (TestNotNull(TEXT("Gauge size box comes from entry WBP"), Size))
            {
                TestEqual(TEXT("Designer gauge width is preserved"), Size->GetWidthOverride(), 12.0f);
            }
        }
    }
    TestTrue(TEXT("Authored vertical layout restores"), Designed->SetCompactLayout(false));
    TestTrue(TEXT("Original vertical panel is reused"), Designed->InfoPanel == Vertical);
    TestTrue(TEXT("Restoring keeps horizontal widget parent"),
        Designed->HorizontalLayout->GetParent() == OriginalParent);

    // 실제 Slate 생성으로 View Binding을 먼저 구성한 뒤 위젯 재사용을 검증한다.
    const TSharedRef<SWidget> DesignedSlate = Designed->TakeWidget();
    Designed->NativeDestruct();
    Designed->NativeConstruct();
    TestNotNull(TEXT("Reconstruct retains the BP ViewModel source"), Designed->ViewModel.Get());
    FBossArmorEntryState UpdatedState;
    UpdatedState.DisplayName = FText::FromString(TEXT("Updated Left Arm"));
    UpdatedState.CurrentArmor = 10.0f;
    UpdatedState.MaxArmor = 10.0f;
    Designed->ViewModel->Initialize(nullptr, UpdatedState);
    const FTerTargetTextLine* UpdatedName = Designed->TextLines.FindByPredicate(
        [Designed](const FTerTargetTextLine& Line)
        {
            return Line.Widget == Designed->ArmorName;
        });
    if (TestNotNull(TEXT("Reconstructed widget receives model text"), UpdatedName))
    {
        TestTrue(TEXT("Name changes still reach reconstructed WBP"),
            UpdatedName->FinalText.EqualTo(UpdatedState.DisplayName));
    }
    // 호환 쉴드는 비워 두되 float 게이지는 최대치 기준 칸과 부분 비율을 유지한다.
    UpdatedState.CurrentArmor = 5.0f;
    Designed->ViewModel->SetArmorData(UpdatedState);
    TestEqual(TEXT("Gauge update leaves no shield models"), Designed->ViewModel->Shields.Num(), 0);
    TestEqual(TEXT("Gauge update retains one capacity cell"), Designed->ShieldEntries->GetAllEntries().Num(), 1);
    TestEqual(TEXT("Five armor uses five percent of a 100-point cell"),
        Designed->GaugeVisuals[0].FillRatio, 0.05f);
    TestEqual(TEXT("Gauge update leaves no bound shield visuals"), Designed->ShieldVisuals.Num(), 0);
    Designed->ViewModel->AdvanceDissolve(1.0f, 0.25f);
    Designed->SetCompactLayout(true);
    TestEqual(TEXT("Horizontal layout receives one gauge cell"), Designed->ShieldEntries->GetAllEntries().Num(), 1);
    Designed->NativeDestruct();

    // 비표시 상태에서도 합류 대기와 이동은 진행하고 월드 delta=0에서는 멈춘다.
    Armor->ResetArmorDocking();
    Armor->ArmorLeaderHoldDuration = 1.0f;
    Armor->ScreenBounds.Init();
    Armor->bHasInfoPosition = false;
    Armor->InfoPanel->SetVisibility(ESlateVisibility::Hidden);
    Parent->InfoPanel->SetVisibility(ESlateVisibility::Hidden);
    Armor->UpdateArmorDocking(Geometry, 0.5f);
    TestEqual(TEXT("Hidden armor advances hold"), Armor->ArmorLeaderElapsed, 0.5f);
    Armor->UpdateArmorDocking(Geometry, 0.0f);
    TestEqual(TEXT("Zero delta preserves hidden hold"), Armor->ArmorLeaderElapsed, 0.5f);
    Armor->UpdateArmorDocking(Geometry, 0.5f);
    TestTrue(TEXT("Hidden armor switches to horizontal layout"), Armor->InfoPanel == Horizontal);
    TestTrue(TEXT("Hidden armor begins docking"),
        Armor->ArmorDockPhase == UTerTargetInfoWidget::EArmorDockPhase::Moving);
    Armor->UpdateArmorDockPlacement(Geometry, 1.0f);
    TestTrue(TEXT("Offscreen armor finishes docked"),
        Armor->ArmorDockPhase == UTerTargetInfoWidget::EArmorDockPhase::Docked);
    TestTrue(TEXT("Docked armor becomes visible without world bounds"), Armor->InfoPanel->IsVisible());

    Parent->ArmorSelectionIndicator = NewObject<UImage>(Parent);
    Parent->TargetViewModel = NewObject<UTerTargetInfoViewModel>(Parent);
    UTerArmorInfoViewModel* SelectedModel = NewObject<UTerArmorInfoViewModel>(Parent);
    SelectedModel->EntryId = TEXT("TEST_SelectedArmor");
    Parent->TargetViewModel->ArmorViewModels = {SelectedModel};
    Parent->TargetViewModel->SetSelectedArmorEntryId(SelectedModel->EntryId);
    Armor->ArmorIndex = 0;
    Parent->ArmorWidgets = {Armor};
    Parent->UpdateArmorSelectionIndicator(Geometry, 0.0f);
    TestTrue(TEXT("Docked selected armor has an indicator"), Parent->SelectedArmorRow.Get() == Armor);
    Parent->UpdateArmorSelectionIndicator(Geometry, Parent->ArmorSelectionBlinkDuration);
    TestEqual(TEXT("Indicator settles opaque after blink"),
        Parent->ArmorSelectionIndicator->GetRenderOpacity(), 1.0f);
    UTerArmorInfoWidget* SecondArmor = NewObject<UTerArmorInfoWidget>();
    SecondArmor->ParentHUD = Parent;
    SecondArmor->ArmorIndex = 1;
    SecondArmor->ArmorDockPhase = UTerTargetInfoWidget::EArmorDockPhase::Docked;
    SecondArmor->InfoPanel = NewObject<UTextBlock>(SecondArmor);
    const TSharedRef<SWidget> SecondPanelSlate = SecondArmor->InfoPanel->TakeWidget();
    SecondArmor->InfoPositionRatio = FVector2D(0.1, 0.8);
    UTerArmorInfoViewModel* SecondModel = NewObject<UTerArmorInfoViewModel>(Parent);
    SecondModel->EntryId = TEXT("TEST_SecondArmor");
    Parent->TargetViewModel->ArmorViewModels.Add(SecondModel);
    Parent->ArmorWidgets.Add(SecondArmor);
    Parent->ArmorSelectionMoveCurve = nullptr;
    const FVector2D PreviousPosition = Parent->ArmorSelectionPosition;
    Parent->TargetViewModel->SetSelectedArmorEntryId(SecondModel->EntryId);
    Parent->UpdateArmorSelectionIndicator(Geometry, 0.0f);
    TestTrue(TEXT("Selection begins at existing position"),
        Parent->ArmorSelectionPosition.Equals(PreviousPosition));
    Parent->UpdateArmorSelectionIndicator(Geometry, Parent->ArmorSelectionMoveDuration * 0.5f);
    FVector2D SecondGoal = SecondArmor->GetInfoPanelPosition(Geometry);
    SecondGoal.X = Parent->GetInfoPanelPosition(Geometry).X;
    SecondGoal += Parent->ArmorSelectionOffset;
    TestTrue(TEXT("Selection interpolates between rows"),
        !Parent->ArmorSelectionPosition.Equals(PreviousPosition)
        && !Parent->ArmorSelectionPosition.Equals(SecondGoal));
    Parent->UpdateArmorSelectionIndicator(Geometry, Parent->ArmorSelectionMoveDuration);
    TestTrue(TEXT("Selection finishes at new row"), Parent->ArmorSelectionPosition.Equals(SecondGoal));
    Parent->TargetViewModel->SetSelectedArmorEntryId(NAME_None);
    Parent->UpdateArmorSelectionIndicator(Geometry, 0.0f);
    TestTrue(TEXT("Center lock hides armor selection"),
        Parent->ArmorSelectionIndicator->GetVisibility() == ESlateVisibility::Hidden);

    // 합류한 부위 재선택은 기존 행 순서와 BP 계층을 유지하며 독립적인 왕복 연출만 실행한다.
    Parent->TargetViewModel->SetSelectedArmorEntryId(SelectedModel->EntryId);
    Parent->UpdateArmorFocusSelection();
    TestTrue(TEXT("Selected docked row starts focus movement"),
        Armor->ArmorFocusPhase == UTerTargetInfoWidget::EArmorFocusPhase::MovingOut);
    TestTrue(TEXT("Focus uses the preauthored Ver panel"), Armor->InfoPanel == Content);
    const int32 OriginalOrder = Armor->ArmorDockOrder;
    const FVector2D FocusStart = Armor->InfoPositionRatio;
    Armor->InfoPositionRatio = FVector2D(0.2, 0.3);
    Armor->UpdateArmorFocus(Geometry, 0.0f);
    TestTrue(TEXT("Paused focus remains at its current start"), Armor->InfoPositionRatio.Equals(FocusStart));
    TestEqual(TEXT("Moving focus hides decorations"), Armor->GetArmorFocusOpacity(), 0.0f);
    Armor->InfoPositionRatio = FVector2D(0.2, 0.3);
    Armor->UpdateArmorFocus(Geometry, Armor->ArmorFocusMoveDuration);
    TestTrue(TEXT("Arrival begins blink stage"),
        Armor->ArmorFocusPhase == UTerTargetInfoWidget::EArmorFocusPhase::Visible);
    Armor->UpdateArmorFocus(Geometry, Armor->ArmorFocusBlinkDuration * 0.25f);
    TestEqual(TEXT("Focus shared blink has a dark interval"), Armor->GetArmorFocusOpacity(), 0.0f);
    Armor->UpdateArmorFocus(Geometry, Armor->ArmorFocusBlinkDuration);
    TestEqual(TEXT("Blink completion holds decorations opaque"), Armor->GetArmorFocusOpacity(), 1.0f);
    Armor->UpdateArmorFocus(Geometry, Armor->ArmorFocusHoldDuration);
    TestTrue(TEXT("Hold completion returns to Hor panel"), Armor->InfoPanel == Horizontal);
    TestTrue(TEXT("Hold completion starts docking"),
        Armor->ArmorDockPhase == UTerTargetInfoWidget::EArmorDockPhase::Moving);
    TestEqual(TEXT("Focus return preserves original dock order"), Armor->ArmorDockOrder, OriginalOrder);
    Armor->UpdateArmorDockPlacement(Geometry, Armor->ArmorDockMoveDuration);
    Parent->UpdateArmorFocusSelection();
    TestTrue(TEXT("Unchanged selection does not repeat focus"),
        Armor->ArmorFocusPhase == UTerTargetInfoWidget::EArmorFocusPhase::None);
    Parent->TargetViewModel->SetSelectedArmorEntryId(NAME_None);
    Parent->UpdateArmorFocusSelection();
    Parent->TargetViewModel->SetSelectedArmorEntryId(SelectedModel->EntryId);
    Parent->UpdateArmorFocusSelection();
    TestTrue(TEXT("Selection change allows focus again"),
        Armor->ArmorFocusPhase == UTerTargetInfoWidget::EArmorFocusPhase::MovingOut);
    Parent->TargetViewModel->SetSelectedArmorEntryId(SecondModel->EntryId);
    Parent->UpdateArmorFocusSelection();
    TestTrue(TEXT("Selecting another part returns previous focus immediately"),
        Armor->ArmorFocusPhase == UTerTargetInfoWidget::EArmorFocusPhase::None
        && Armor->ArmorDockPhase == UTerTargetInfoWidget::EArmorDockPhase::Moving);
    TestTrue(TEXT("Focus never reparents Ver widget"), Content->GetParent() == Root);

    // 보이는 아머는 복호화 완료 후 Hold → 코너스캔 축소(Settled)가 끝나야 합류를 시작한다.
    Armor->ResetArmorDocking();
    Armor->LeaderAlpha = 1.0f;
    Armor->bTextRevealStarted = true;
    Armor->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Complete;
    Armor->ScreenBounds = FBox2D(FVector2D(100, 100), FVector2D(200, 200));
    Armor->InfoPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Parent->InfoPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Armor->MarkerPhase = ETerTargetMarkerPhase::Hold;
    Armor->UpdateArmorDocking(Geometry, Armor->ArmorLeaderHoldDuration);
    TestTrue(TEXT("Visible armor waits for the corner scan shrink after hold"),
        Armor->ArmorDockPhase == UTerTargetInfoWidget::EArmorDockPhase::Leader);
    Armor->MarkerPhase = ETerTargetMarkerPhase::Settled;
    Armor->UpdateArmorDocking(Geometry, 0.0f);
    TestTrue(TEXT("Visible armor docks once the shrink settles"),
        Armor->ArmorDockPhase == UTerTargetInfoWidget::EArmorDockPhase::Moving);

    // 배치 실패는 숨김 연출과 구분하고 최초 진입에서도 Hold 없이 가로 목록으로 합류한다.
    Armor->TargetViewModel = Parent->TargetViewModel;
    Armor->bTargetInfoEnabled = true;
    Armor->InfoKind = ETerTargetInfoKind::Armor;
    Armor->ArmorLeaderHoldDuration = 100.0f;
    Armor->ArmorPlacementOverlapTolerance = 0.0f;
    Armor->ArmorPlacementEdgeTolerance = 0.0f;
    Parent->ScreenBounds = FBox2D(FVector2D(400, 250), FVector2D(600, 550));
    for (int32 FailureCase = 0; FailureCase < 3; ++FailureCase)
    {
        Armor->ResetArmorDocking();
        Armor->MarkerPhase = ETerTargetMarkerPhase::Settled;
        Armor->bHasInfoPosition = false;
        Armor->TopExcludedRatio = Armor->BottomExcludedRatio = FailureCase == 1 ? 0.45f : 0.0f;
        Armor->ScreenBounds = FBox2D(FVector2D(450, 300), FVector2D(470, 320));
        Armor->ExtraAvoidanceBounds.Reset();
        Content->ForceLayoutPrepass();
        if (FailureCase == 0) Armor->ScreenBounds.Init();
        if (FailureCase == 1)
        {
            Armor->ScreenBounds = FBox2D(FVector2D(450, 40), FVector2D(470, 60));
        }
        if (FailureCase == 2)
        {
            Armor->ExtraAvoidanceBounds.Add(FBox2D(FVector2D::ZeroVector, Geometry.GetLocalSize()));
        }
        const FGeometry SmallGeometry = FGeometry::MakeRoot(FVector2D(1000, 100),
            FSlateLayoutTransform(1.0f));
        const FGeometry& TestGeometry = FailureCase == 1 ? SmallGeometry : Geometry;
        Armor->UpdateInfoPlacement(TestGeometry, 0.1f);
        TestTrue(TEXT("Unplaceable armor reports fallback"), Armor->bInfoFallback);
        Armor->UpdateArmorDocking(TestGeometry, 0.0f);
        TestTrue(TEXT("Unplaceable armor skips hold and uses Hor"), Armor->InfoPanel == Horizontal
            && Armor->ArmorDockPhase == UTerTargetInfoWidget::EArmorDockPhase::Moving);
        TestEqual(TEXT("Fallback does not consume the configured hold"), Armor->ArmorLeaderElapsed, 0.0f);
        Armor->UpdateArmorDockPlacement(TestGeometry, Armor->ArmorDockMoveDuration);
        const int32 FallbackOrder = Armor->ArmorDockOrder;
        TestTrue(TEXT("Docked fallback can be selected"), Armor->BeginArmorFocus());
        Armor->UpdateInfoPlacement(TestGeometry, 0.1f);
        Armor->UpdateArmorFocus(TestGeometry, FMath::Max(0.05f, Armor->ArmorFocusMoveDuration));
        Armor->UpdateArmorFocus(TestGeometry, Armor->ArmorFocusBlinkDuration);
        TestTrue(TEXT("Unplaceable selected armor stays in focus for the configured hold"),
            Armor->ArmorFocusPhase == UTerTargetInfoWidget::EArmorFocusPhase::Visible);
        Armor->UpdateArmorFocus(TestGeometry, Armor->GetArmorFocusHoldDuration());
        TestTrue(TEXT("Unplaceable selected armor returns after the hold"),
            Armor->ArmorFocusPhase == UTerTargetInfoWidget::EArmorFocusPhase::None
            && Armor->InfoPanel == Horizontal);
        TestEqual(TEXT("Fallback focus return preserves row order"), Armor->ArmorDockOrder, FallbackOrder);
    }
    // 엄격한 좌우 공간이 모자라도 소폭 겹침·화면 여유로 배치할 수 있으면 합류하지 않는다.
    Armor->ResetArmorDocking();
    Armor->MarkerPhase = ETerTargetMarkerPhase::Settled;
    Armor->bHasInfoPosition = false;
    Armor->TopExcludedRatio = Armor->BottomExcludedRatio = 0.0f;
    Armor->ExtraAvoidanceBounds.Reset();
    Armor->ScreenBounds = FBox2D(FVector2D(450, 300), FVector2D(470, 320));
    Content->ForceLayoutPrepass();
    const double ArmorWidth = Content->GetDesiredSize().X;
    Parent->ScreenBounds = FBox2D(FVector2D(0, 0),
        FVector2D(Geometry.GetLocalSize().X - ArmorWidth * 0.85, Geometry.GetLocalSize().Y));
    Armor->UpdateInfoPlacement(Geometry, 0.1f);
    TestTrue(TEXT("Strict placement rejects a slightly narrow side gap"), Armor->bInfoFallback);
    Armor->ArmorPlacementOverlapTolerance = 48.0f;
    Armor->ArmorPlacementEdgeTolerance = 64.0f;
    Armor->UpdateInfoPlacement(Geometry, 0.1f);
    TestFalse(TEXT("Relaxed placement keeps the armor leader"), Armor->bInfoFallback);
    TestTrue(TEXT("Relaxed armor panel remains visible"), Armor->InfoPanel->IsVisible());
    Armor->ExtraAvoidanceBounds.Add(FBox2D(FVector2D::ZeroVector, Geometry.GetLocalSize()));
    Armor->UpdateInfoPlacement(Geometry, 0.1f);
    TestTrue(TEXT("A fully blocked viewport still falls back"), Armor->bInfoFallback);

    // ArmorInfo는 기존 ArmorVM 변경만 구독하고 이름과 같은 복호화 경로의 두 번째 행을 사용한다.
    Armor->ArmorInfo = NewObject<UTextBlock>(Armor);
    const TSharedRef<SWidget> ValueSlate = Armor->ArmorInfo->TakeWidget();
    UTerArmorInfoViewModel* ValueModel = NewObject<UTerArmorInfoViewModel>(Armor);
    FBossArmorEntryState ValueState;
    ValueState.CurrentArmor = 320.0f;
    ValueState.MaxArmor = 500.0f;
    ValueModel->Initialize(nullptr, ValueState);
    Armor->bTextRevealStarted = false;
    Armor->SetArmorViewModel(ValueModel);
    Armor->SetArmorValueText(ValueModel->GetArmorText());
    TestEqual(TEXT("ArmorInfo receives current / maximum from MVVM"),
        Armor->ArmorInfo->GetText().ToString(), FString(TEXT("320 / 500")));
    Armor->ResetTextReveal();
    Armor->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Complete;
    Armor->InfoPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Armor->UpdateTextReveal(0.0f);
    const FTerTargetTextLine* ValueLine = Armor->TextLines.FindByPredicate(
        [&](const FTerTargetTextLine& Line) { return Line.Widget == Armor->ArmorInfo; });
    TestTrue(TEXT("ArmorInfo participates in decryption as row 1"), ValueLine && ValueLine->Row == 1);
    Armor->UpdateTextReveal(10.0f);
    TestEqual(TEXT("Decryption settles to the armor values"),
        Armor->ArmorInfo->GetText().ToString(), FString(TEXT("320 / 500")));
    ValueState.CurrentArmor = 150.0f;
    ValueModel->SetArmorData(ValueState);
    Armor->SetArmorValueText(ValueModel->GetArmorText());
    TestEqual(TEXT("Current armor notification refreshes the value"),
        Armor->ArmorInfo->GetText().ToString(), FString(TEXT("150 / 500")));
    ValueState.MaxArmor = 600.0f;
    ValueModel->SetArmorData(ValueState);
    Armor->SetArmorValueText(ValueModel->GetArmorText());
    TestEqual(TEXT("Maximum armor notification refreshes the value"),
        Armor->ArmorInfo->GetText().ToString(), FString(TEXT("150 / 600")));
    const int32 ValueLineCount = Armor->TextLines.Num();
    ValueModel->SetArmorData(ValueState);
    Armor->SetArmorValueText(ValueModel->GetArmorText());
    TestEqual(TEXT("Unchanged values do not add text animations"), Armor->TextLines.Num(), ValueLineCount);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerCombinedArmorTextDockingTest,
    "Ter.UI.TargetInfo.CombinedArmorTextDocking",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerCombinedArmorTextDockingTest::RunTest(const FString& Parameters)
{
    UTerTargetInfoWidget* Parent = NewObject<UTerArmorInfoWidget>();
    Parent->InfoPanel = NewObject<UVerticalBox>(Parent);
    UTerTargetInfoProfile* Profile = NewObject<UTerTargetInfoProfile>(Parent);
    Profile->ScanSequence.ArmorPlacement = ETerTargetInfoArmorPlacement::Combined;
    Parent->ActiveTargetProfile = Profile;

    UTerTargetInfoWidget* Armor = NewObject<UTerArmorInfoWidget>();
    Armor->ParentHUD = Parent;
    Armor->InfoPanel = NewObject<UVerticalBox>(Armor);
    UTextBlock* DetachedText = NewObject<UTextBlock>(Armor);
    FTerTargetTextLine& Line = Armor->TextLines.AddDefaulted_GetRef();
    Line.Widget = DetachedText;

    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1000, 800), FSlateLayoutTransform());
    for (int32 Repeat = 0; Repeat < 3; ++Repeat)
    {
        Armor->ArmorDockPhase = UTerTargetInfoWidget::EArmorDockPhase::Moving;
        Armor->InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
        DetachedText->SetRenderOpacity(1.0f);
        Line.PaintAlpha = 1.0f;

        TestTrue(TEXT("Combined armor uses dock placement"), Armor->UpdateArmorDockPlacement(Geometry, 10.0f));
        TestFalse(TEXT("Combined armor hides the part panel"), Armor->InfoPanel->IsVisible());
        TestEqual(TEXT("Detached armor value no longer paints through Slate"), DetachedText->GetRenderOpacity(), 0.0f);
        TestEqual(TEXT("Detached armor value no longer paints as glyphs"), Line.PaintAlpha, 0.0f);
    }
    return true;
}
#endif
