#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Camera/TerCameraTags.h"
#include "Components/TextBlock.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerInventorySocketWidget.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerElectronicGaugeWidget.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "Items/TerItemTags.h"
#include "UI/Viewmodel/TerEquipmentViewModel.h"

// --- 위젯 수명과 화면 갱신 -----------------------------

UTerInventoryPlayerWidget::UTerInventoryPlayerWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    SocketCameraProfiles.Add(TerEquipmentSlotTags::CharacterModule_Torso, TerCameraTags::Profile_UI_Inventory_Equipment_Torso1);
    SocketCameraProfiles.Add(TerEquipmentSlotTags::CharacterModule_Arm, TerCameraTags::Profile_UI_Inventory_Equipment_Arm1);
    SocketCameraProfiles.Add(TerEquipmentSlotTags::CharacterModule_Leg, TerCameraTags::Profile_UI_Inventory_Equipment_Leg1);
    // --- 외형 화면은 모든 부위에서 기본 전신 구도로 고정한다(사용자 2026-11-25): WBP_AppearanceWidget이 Elly 프로필을
    // Overview로 두고 이 맵을 비운다. 그래서 여기에는 외형 칸을 넣지 않는다.
    // --- 기존 인벤토리는 외형 아이템을 보이지 않는다. 외형 화면 WBP는 이 값을 비우고 Required에 Cosmetic을 둔다.
    ExcludedItemCategories.AddTag(TerItemTags::Category_Cosmetic);
}

void UTerInventoryPlayerWidget::NativeConstruct()
{
    Super::NativeConstruct();
    GatherModuleWidgets();
    if (EquipmentViewModel)
    {
        EquipmentViewModel->SetItemCategoryFilter(RequiredItemCategories, ExcludedItemCategories);
    }
    if (WBP_ElectronicGauge)
    {
        WBP_ElectronicGauge->SetEquipmentViewModel(EquipmentViewModel);
    }
    if (EquippedModuleInfo)
    {
        EquippedModuleInfo->SetCardBackgrounds(EquippedCardBackground, SelectedCardBackground);
    }
    if (SelectedModuleInfo)
    {
        SelectedModuleInfo->SetCardBackgrounds(EquippedCardBackground, SelectedCardBackground);
    }
    MenuOwner = GetTypedOuter<UTerInventoryScreen>();
    UnbindModuleInputs();
    BindModuleInputs();
    UpdateInventoryKeyHints(CurrentModulePhase);
    if (MenuOwner.IsValid())
    {
        MenuOwner->OnActivated().AddUObject(this, &ThisClass::HandleMenuActivated);
        MenuOwner->OnDeactivated().AddUObject(this, &ThisClass::EndBodyOutline);
        MenuOwner->OnDeactivated().AddUObject(this, &ThisClass::ClearModuleHover);
        MenuOwner->OnDeactivated().AddUObject(this, &ThisClass::RestoreInventoryListOpacity);
    }
    OnNativeVisibilityChanged.AddUObject(this, &ThisClass::HandleVisibilityChanged);
    HandleMenuActivated();
}

void UTerInventoryPlayerWidget::NativeDestruct()
{
    RestoreInventoryListOpacity();
    ClearModuleHover();
    bNavigationFocusPending = false;
    UnbindModuleInputs();
    ModuleSocketCloseRemaining = -1.0f;
    ResetSocketSelection();
    SetEquipmentViewModel(nullptr);
    if (MenuOwner.IsValid())
    {
        MenuOwner->OnActivated().RemoveAll(this);
        MenuOwner->OnDeactivated().RemoveAll(this);
    }
    OnNativeVisibilityChanged.RemoveAll(this);
    MenuOwner.Reset();
    EndBodyOutline();
    Super::NativeDestruct();
}

void UTerInventoryPlayerWidget::HandleMenuActivated()
{
    if (IsDesignTime() || !IsVisible() || (MenuOwner.IsValid() && !MenuOwner->IsActivated()))
    {
        return;
    }
    for (UTerKeyHintWidget* Hint : {InventoryPreviousModuleHint.Get(), InventoryModuleLeft.Get()})
    {
        if (Hint)
        {
            Hint->SetPlayerMappingName(TerInventoryNavigation::PreviousMapping);
        }
    }
    for (UTerKeyHintWidget* Hint : {InventoryNextModuleHint.Get(), InventoryModuleRight.Get()})
    {
        if (Hint)
        {
            Hint->SetPlayerMappingName(TerInventoryNavigation::NextMapping);
        }
    }
    BeginBodyOutline();
}

void UTerInventoryPlayerWidget::HandleVisibilityChanged(ESlateVisibility NewVisibility)
{
    if (NewVisibility == ESlateVisibility::Collapsed || NewVisibility == ESlateVisibility::Hidden)
    {
        ClearModuleHover();
        EndBodyOutline();
    }
    else
    {
        HandleMenuActivated();
    }
}

void UTerInventoryPlayerWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    UpdateModuleDock(DeltaTime);
    if (!Geometry.GetLocalSize().Equals(ModulePlacementSize))
    {
        ModulePlacementSize = Geometry.GetLocalSize();
        bModulePlacementPending = true;
    }
    if (bModulePlacementPending)
    {
        // --- Overview 대상의 지오메트리가 준비된 뒤 또는 화면 크기 변경 후 모든 Preview 위치를 다시 맞춘다.
        bModulePlacementPending = false;
        UpdateModuleLinkFrames(false);
    }
    else if (ModuleDockStage == EModuleDockStage::Focused)
    {
        // --- 목록이 열린 뒤 레이아웃이 재배치돼도 Overview 대상을 따라간다.
        UpdateModuleLinkFrames(true);
    }
    UpdateModuleHover(DeltaTime);
    UpdateModuleSocketClose(DeltaTime);
    UpdateSelectionIndicator(DeltaTime);
    UpdateInventorySelectionBar(DeltaTime);
    UpdateEquipmentPowerGauge(DeltaTime);
    UpdatePendingSocketFocus();
    if (PendingInventoryListOpacity.IsSet())
    {
        UpdateInventoryItemsEntrance();
    }
    const APlayerController* Player = GetOwningPlayer();
    if (!bShowBodyLeaders || !IsVisible() || !Player
        || (MenuOwner.IsValid() && !MenuOwner->IsActivated()))
    {
        EndBodyOutline();
        return;
    }
    if (BodyOutlinePawn.Get() != Player->GetPawn())
    {
        EndBodyOutline();
    }
    if (!BodyOutlineMID)
    {
        BeginBodyOutline();
    }
    UpdateBodyOutline();
}

void UTerInventoryPlayerWidget::ReplayInventoryText()
{
    for (FName Name : RevealTextNames)
    {
        UTerUIEffectLibrary::RevealWidgetText(this, Cast<UTextBlock>(GetWidgetFromName(Name)), TextReveal);
    }
}
