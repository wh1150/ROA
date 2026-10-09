#include "Misc/AutomationTest.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Curves/CurveFloat.h"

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
    Armor->WidgetTree->RootWidget = Content;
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
    return true;
}
#endif
