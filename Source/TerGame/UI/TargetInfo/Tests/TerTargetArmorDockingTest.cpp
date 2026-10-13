#include "Misc/AutomationTest.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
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
    Armor->ShieldRow = Armor->WidgetTree->ConstructWidget<UHorizontalBox>();
    UVerticalBoxSlot* NameSlot = Content->AddChildToVerticalBox(Armor->ArmorName);
    NameSlot->SetPadding(FMargin(3, 4, 5, 6));
    Content->AddChildToVerticalBox(Armor->ShieldRow);
    USpacer* Spacer = Armor->WidgetTree->ConstructWidget<USpacer>();
    Content->AddChildToVerticalBox(Spacer);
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

    // 기본 모드는 원래 배치를 유지하며, 선택한 모드만 대기 후 합류한다.
    Armor->UpdateArmorDocking(Geometry, 10.0f);
    TestTrue(TEXT("Default keeps leader layout"),
        Armor->ArmorDockPhase == UTerTargetInfoWidget::EArmorDockPhase::Leader);
    Armor->ArmorEndMode = ETerArmorInfoEndMode::DockBelowHealth;
    Armor->ArmorLeaderHoldDuration = 1.0f;
    Armor->UpdateArmorDocking(Geometry, 0.5f);
    TestEqual(TEXT("Hold preserves original children"), Content->GetChildrenCount(), 3);
    Armor->UpdateArmorDocking(Geometry, 0.5f);
    TestEqual(TEXT("Dock uses a single horizontal row"), Content->GetChildrenCount(), 1);
    if (!TestNotNull(TEXT("Compact layout was created"), Armor->CompactRow.Get())) return false;
    TestTrue(TEXT("Name widget identity is preserved"),
        Armor->CompactRow->GetChildAt(0) == Armor->ArmorName);
    TestTrue(TEXT("Shield row identity is preserved"),
        Armor->CompactRow->GetChildAt(1) == Armor->ShieldRow);
    const UHorizontalBoxSlot* CompactNameSlot =
        CastChecked<UHorizontalBoxSlot>(Armor->ArmorName->Slot);
    const UHorizontalBoxSlot* CompactShieldSlot =
        CastChecked<UHorizontalBoxSlot>(Armor->ShieldRow->Slot);
    TestEqual(TEXT("Compact name keeps desired width"),
        CompactNameSlot->GetSize().SizeRule.GetValue(), ESlateSizeRule::Automatic);
    TestEqual(TEXT("Compact shields keep desired width"),
        CompactShieldSlot->GetSize().SizeRule.GetValue(), ESlateSizeRule::Automatic);
    TestEqual(TEXT("Compact shields are vertically centered"),
        CompactShieldSlot->GetVerticalAlignment(), VAlign_Center);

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

    // 지정한 가로 WBP 패널은 상태를 가진 HUD를 교체하지 않고 레이아웃만 교체한다.
    UTerArmorInfoWidget* Horizontal = NewObject<UTerArmorInfoWidget>();
    Horizontal->WidgetTree = NewObject<UWidgetTree>(Horizontal);
    UHorizontalBox* HorizontalPanel = Horizontal->WidgetTree->ConstructWidget<UHorizontalBox>();
    Horizontal->WidgetTree->RootWidget = HorizontalPanel;
    Horizontal->InfoPanel = HorizontalPanel;
    Horizontal->ArmorName = Horizontal->WidgetTree->ConstructWidget<UTextBlock>();
    Horizontal->ArmorName->SetMinDesiredWidth(60.0f);
    Horizontal->ShieldRow = Horizontal->WidgetTree->ConstructWidget<UHorizontalBox>();
    HorizontalPanel->AddChildToHorizontalBox(Horizontal->ArmorName);
    HorizontalPanel->AddChildToHorizontalBox(Horizontal->ShieldRow);
    Armor->HorizontalLayoutClass = UTerArmorInfoWidget::StaticClass();
    Armor->HorizontalLayout = Horizontal;
    Armor->ViewModel = NewObject<UTerArmorInfoViewModel>(Armor);
    Armor->ViewModel->DisplayName = FText::FromString(TEXT("Left Arm"));
    UTerArmorShieldViewModel* Shield = NewObject<UTerArmorShieldViewModel>(Armor->ViewModel);
    Shield->Initialize(ETerArmorShieldType::WeakShield);
    Shield->BreakShield();
    Shield->AdvanceDissolve(0.1f, 1.0f);
    Armor->ViewModel->Shields.Add(Shield);
    Armor->SetInfoText(Armor->ArmorName, Armor->ViewModel->DisplayName, 0);
    const int32 Seed = Armor->TextLines[0].RevealSeed;
    const FMargin PanelPadding = CastChecked<UOverlaySlot>(Content->Slot)->GetPadding();
    Armor->TextRevealElapsed = 0.4f;
    TestTrue(TEXT("Designer horizontal layout can be activated"), Armor->SetCompactLayout(true));
    TestTrue(TEXT("Horizontal BP panel is displayed"), Armor->InfoPanel == HorizontalPanel);
    TestTrue(TEXT("Text animation transfers to the horizontal name"),
        Armor->TextLines[0].Widget == Horizontal->ArmorName);
    TestEqual(TEXT("Text seed survives layout switching"), Armor->TextLines[0].RevealSeed, Seed);
    TestEqual(TEXT("Text clock survives layout switching"), Armor->TextRevealElapsed, 0.4f);
    TestEqual(TEXT("Broken shield state survives layout switching"), Shield->DissolveAmount, 0.1f);
    TestTrue(TEXT("The same shield model feeds the horizontal icons"),
        Armor->ShieldVisuals[0].Model == Shield);
    USizeBox* ShieldSize = CastChecked<USizeBox>(Armor->ShieldVisuals[0].Image->GetParent());
    const UHorizontalBoxSlot* ShieldIconSlot = CastChecked<UHorizontalBoxSlot>(ShieldSize->Slot);
    TestEqual(TEXT("Shield icon slot keeps its requested width"),
        ShieldIconSlot->GetSize().SizeRule.GetValue(), ESlateSizeRule::Automatic);
    TestEqual(TEXT("Shield icon is horizontally centered without stretching"),
        ShieldIconSlot->GetHorizontalAlignment(), HAlign_Center);
    TestEqual(TEXT("Shield icon is vertically centered without stretching"),
        ShieldIconSlot->GetVerticalAlignment(), VAlign_Center);
    TestEqual(TEXT("Shield width override matches the selected layout"),
        ShieldSize->GetWidthOverride(), static_cast<float>(Horizontal->ShieldIconSize.X));
    TestEqual(TEXT("Shield height override matches the selected layout"),
        ShieldSize->GetHeightOverride(), static_cast<float>(Horizontal->ShieldIconSize.Y));
    TestEqual(TEXT("Horizontal designer name width is preserved"),
        Horizontal->ArmorName->GetMinDesiredWidth(), 60.0f);
    TestTrue(TEXT("Designer vertical layout can be restored"), Armor->SetCompactLayout(false));
    TestTrue(TEXT("Vertical BP panel is restored"), Armor->InfoPanel == Content);
    TestEqual(TEXT("Outer panel padding is restored"),
        CastChecked<UOverlaySlot>(Content->Slot)->GetPadding(), PanelPadding);

    UClass* HorizontalClass = LoadClass<UTerArmorInfoWidget>(nullptr,
        TEXT("/Game/Ter/UI/Hud/TargetInfo/WBP_ArmorInfoHorWidget.WBP_ArmorInfoHorWidget_C"));
    if (!TestNotNull(TEXT("User horizontal WBP class loads"), HorizontalClass)) return false;
    UTerArmorInfoWidget* Designed = NewObject<UTerArmorInfoWidget>(GetTransientPackage(),
        HorizontalClass);
    TestTrue(TEXT("User horizontal WBP initializes"), Designed->Initialize());
    TestNotNull(TEXT("User horizontal WBP binds its name"), Designed->ArmorName.Get());
    TestNotNull(TEXT("User horizontal WBP binds its shield row"), Designed->ShieldRow.Get());
    Designed->InfoPanel = Designed->WidgetTree->FindWidget(TEXT("InfoContent"));
    Armor->HorizontalLayout = Designed;
    TestTrue(TEXT("Actual horizontal WBP layout can be activated"), Armor->SetCompactLayout(true));
    TestTrue(TEXT("Actual WBP supplies the displayed horizontal panel"),
        Armor->InfoPanel == Designed->InfoPanel);
    TestTrue(TEXT("Actual WBP restores the original vertical panel"), Armor->SetCompactLayout(false));
    return true;
}
#endif
