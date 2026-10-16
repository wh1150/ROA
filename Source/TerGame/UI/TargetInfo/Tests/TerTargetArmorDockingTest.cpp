#include "Misc/AutomationTest.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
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
    Designed->ViewModel->DisplayName = FText::FromString(TEXT("Left Arm"));
    UTerArmorShieldViewModel* Shield = NewObject<UTerArmorShieldViewModel>(Designed->ViewModel);
    Shield->Initialize(ETerArmorShieldType::WeakShield);
    Designed->ViewModel->Shields.Add(Shield);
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
    if (TestEqual(TEXT("Native manager creates one BP shield entry"), Designed->ShieldVisuals.Num(), 1))
    {
        TestTrue(TEXT("BP image receives the same shield model"), Designed->ShieldVisuals[0].Model == Shield);
        TestNotNull(TEXT("Designer brush survives without a texture override"),
            Designed->ShieldVisuals[0].Image->GetBrush().GetResourceObject());
        TestTrue(TEXT("Designer icon is configured visible"),
            Designed->ShieldVisuals[0].Image->GetVisibility() == ESlateVisibility::HitTestInvisible);
        USizeBox* Size = Cast<USizeBox>(Designed->ShieldVisuals[0].Image->GetParent());
        if (TestNotNull(TEXT("Shield size box comes from entry WBP"), Size))
        {
            TestEqual(TEXT("Designer shield width is preserved"), Size->GetWidthOverride(), 12.0f);
        }
    }
    TestTrue(TEXT("Authored vertical layout restores"), Designed->SetCompactLayout(false));
    TestTrue(TEXT("Original vertical panel is reused"), Designed->InfoPanel == Vertical);
    TestTrue(TEXT("Restoring keeps horizontal widget parent"),
        Designed->HorizontalLayout->GetParent() == OriginalParent);

    // 동일한 WBP를 다시 표시한 뒤에도 모델 구독과 이름 변경 통지가 이어져야 한다.
    Designed->NativeDestruct();
    Designed->NativeConstruct();
    TestTrue(TEXT("Reconstruct restores ViewModel subscriptions"), Designed->bViewModelDelegatesBound);
    FBossArmorEntryState UpdatedState;
    UpdatedState.DisplayName = FText::FromString(TEXT("Updated Left Arm"));
    UpdatedState.WeakArmor = 1;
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
    // 실제 BP 엔트리 클래스를 사용해 종류별 생성·파괴·복구·가로 전환을 함께 확인한다.
    UpdatedState.SpecialArmor = 1;
    UpdatedState.StrongArmor = 2;
    UpdatedState.WeakArmor = 3;
    Designed->ViewModel->SetArmorData(UpdatedState);
    TestEqual(TEXT("One entry per shield"), Designed->ShieldEntries->GetAllEntries().Num(), 6);
    TestEqual(TEXT("Every entry binds one model"), Designed->ShieldVisuals.Num(), 6);
    if (Designed->ShieldVisuals.Num() == 6)
    {
        TestTrue(TEXT("Skill type is first"),
            Designed->ShieldVisuals[0].Model->ArmorType == ETerArmorShieldType::SkillShield);
        TestTrue(TEXT("Hard type follows skill"),
            Designed->ShieldVisuals[1].Model->ArmorType == ETerArmorShieldType::HardShield);
        TestTrue(TEXT("Weak type is last"),
            Designed->ShieldVisuals[5].Model->ArmorType == ETerArmorShieldType::WeakShield);
        UImage* BrokenImage = Designed->ShieldVisuals[5].Image;
        UpdatedState.WeakArmor = 2;
        Designed->ViewModel->SetArmorData(UpdatedState);
        TestTrue(TEXT("Breaking updates the bound icon"), Designed->ShieldVisuals[5].Model->bBroken);
        TestTrue(TEXT("Breaking keeps the icon for dissolve"),
            Designed->ShieldVisuals[5].Image == BrokenImage);
        Designed->ViewModel->AdvanceDissolve(1.0f, 0.25f);
        TestEqual(TEXT("Dissolved icon is removed"), Designed->ShieldEntries->GetAllEntries().Num(), 5);
        UpdatedState.WeakArmor = 3;
        Designed->ViewModel->SetArmorData(UpdatedState);
        TestEqual(TEXT("Restore adds an icon"), Designed->ShieldEntries->GetAllEntries().Num(), 6);
        Designed->SetCompactLayout(true);
        TestEqual(TEXT("Horizontal layout receives all icons"),
            Designed->ShieldEntries->GetAllEntries().Num(), 6);
    }
    Designed->NativeDestruct();
    return true;
}
#endif
