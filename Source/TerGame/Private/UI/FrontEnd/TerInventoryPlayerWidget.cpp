#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "CommonInputSubsystem.h"
#include "Camera/TerCameraTags.h"
#include "Components/TextBlock.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerInventorySocketWidget.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

// --- 위젯 수명과 화면 갱신 -----------------------------

UTerInventoryPlayerWidget::UTerInventoryPlayerWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    SocketCameraProfiles.Add(TerEquipmentSlotTags::CharacterModule_Torso, TerCameraTags::Profile_UI_Inventory_Equipment_Torso1);
    SocketCameraProfiles.Add(TerEquipmentSlotTags::CharacterModule_Arm, TerCameraTags::Profile_UI_Inventory_Equipment_Arm1);
    SocketCameraProfiles.Add(TerEquipmentSlotTags::CharacterModule_Leg, TerCameraTags::Profile_UI_Inventory_Equipment_Leg1);
}

void UTerInventoryPlayerWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (EquipedSocketInfo)
    {
        EquipedSocketInfo->SetCardBackgrounds(EquippedCardBackground);
    }
    if (SelectedSocketInfo)
    {
        SelectedSocketInfo->SetCardBackgrounds(EquippedCardBackground, SelectedCardBackground);
    }
    MenuOwner = GetTypedOuter<UTerInventoryScreen>();
    UnbindModuleInputs();
    BindModuleInputs();
    if (UCommonInputSubsystem* Input = GetOwningLocalPlayer() ? UCommonInputSubsystem::Get(GetOwningLocalPlayer()) : nullptr)
    {
        Input->OnInputMethodChangedNative.AddUObject(this, &ThisClass::UpdateInventoryDirectionGlyphs);
        UpdateInventoryDirectionGlyphs(Input->GetCurrentInputType());
    }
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
    if (UCommonInputSubsystem* Input = GetOwningLocalPlayer() ? UCommonInputSubsystem::Get(GetOwningLocalPlayer()) : nullptr)
    {
        Input->OnInputMethodChangedNative.RemoveAll(this);
    }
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
    if (InventoryPreviousModuleHint)
    {
        InventoryPreviousModuleHint->SetPlayerMappingName(TerInventoryNavigation::PreviousMapping);
    }
    if (InventoryNextModuleHint)
    {
        InventoryNextModuleHint->SetPlayerMappingName(TerInventoryNavigation::NextMapping);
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
    if (ModuleDockStage == EModuleDockStage::Focused)
    {
        // --- 목록이 열린 뒤 레이아웃이 재배치돼도 도킹 앵커를 따라간다.
        UpdateModuleLinkFrames(true);
    }
    UpdateModuleHover(DeltaTime);
    UpdateModuleSocketClose(DeltaTime);
    UpdateSelectionIndicator(DeltaTime);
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
