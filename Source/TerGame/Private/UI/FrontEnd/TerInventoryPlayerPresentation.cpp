#include "UI/FrontEnd/TerInventoryPlayerWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/Viewmodel/TerEquipmentViewModel.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"
#include "Items/TerItemInstance.h"

void UTerInventoryPlayerWidget::BindModuleInputs()
{
    if (CharacterModuleLink)
    {
        CharacterModuleLink->OnPhaseRequested.AddUniqueDynamic(this, &ThisClass::SelectModulePhase);
    }
    if (WeaponModuleLink)
    {
        WeaponModuleLink->OnPhaseRequested.AddUniqueDynamic(this, &ThisClass::SelectModulePhase);
    }
    if (SugetModuleLink)
    {
        SugetModuleLink->OnPhaseRequested.AddUniqueDynamic(this, &ThisClass::SelectModulePhase);
    }
    if (CharacterPhaseButton)
    {
        CharacterPhaseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectCharacterModules);
    }
    if (WeaponPhaseButton)
    {
        WeaponPhaseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectWeaponModules);
    }
    if (SugetPhaseButton)
    {
        SugetPhaseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectSugetModules);
    }
    if (Button_105)
    {
        Button_105->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectPreviousModules);
    }
    if (Button_1)
    {
        Button_1->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectNextModules);
    }
    if (ModuleSocketList)
    {
        ModuleSocketList->OnItemClicked().AddUObject(this, &ThisClass::SelectModuleSocket);
    }
    if (CommonListView_88)
    {
        CommonListView_88->OnItemClicked().AddUObject(this, &ThisClass::HandleInventoryItemClicked);
    }
}

void UTerInventoryPlayerWidget::UnbindModuleInputs()
{
    if (CommonListView_88)
    {
        CommonListView_88->OnItemClicked().RemoveAll(this);
    }
    if (CharacterModuleLink)
    {
        CharacterModuleLink->OnPhaseRequested.RemoveDynamic(this, &ThisClass::SelectModulePhase);
    }
    if (WeaponModuleLink)
    {
        WeaponModuleLink->OnPhaseRequested.RemoveDynamic(this, &ThisClass::SelectModulePhase);
    }
    if (SugetModuleLink)
    {
        SugetModuleLink->OnPhaseRequested.RemoveDynamic(this, &ThisClass::SelectModulePhase);
    }
    if (CharacterPhaseButton)
    {
        CharacterPhaseButton->OnClicked.RemoveDynamic(this, &ThisClass::SelectCharacterModules);
    }
    if (WeaponPhaseButton)
    {
        WeaponPhaseButton->OnClicked.RemoveDynamic(this, &ThisClass::SelectWeaponModules);
    }
    if (SugetPhaseButton)
    {
        SugetPhaseButton->OnClicked.RemoveDynamic(this, &ThisClass::SelectSugetModules);
    }
    if (Button_105)
    {
        Button_105->OnClicked.RemoveDynamic(this, &ThisClass::SelectPreviousModules);
    }
    if (Button_1)
    {
        Button_1->OnClicked.RemoveDynamic(this, &ThisClass::SelectNextModules);
    }
    if (ModuleSocketList)
    {
        ModuleSocketList->OnItemClicked().RemoveAll(this);
    }
}

void UTerInventoryPlayerWidget::SelectCharacterModules()
{
    NavigateModulePhase(ETerInventoryModulePhase::Character);
}

void UTerInventoryPlayerWidget::SelectWeaponModules()
{
    NavigateModulePhase(ETerInventoryModulePhase::Weapon);
}

void UTerInventoryPlayerWidget::SelectSugetModules()
{
    NavigateModulePhase(ETerInventoryModulePhase::Suget);
}

void UTerInventoryPlayerWidget::SelectPreviousModules()
{
    CycleModulePhase(-1);
}

void UTerInventoryPlayerWidget::SelectNextModules()
{
    CycleModulePhase(1);
}

void UTerInventoryPlayerWidget::ReplayModuleLinks(bool bBlinkOnly)
{
    for (UTerInventoryModuleLinkWidget* Link : {CharacterModuleLink.Get(), WeaponModuleLink.Get(),
        SugetModuleLink.Get()})
    {
        if (Link)
        {
            Link->ReplayReveal(bBlinkOnly);
        }
    }
}

void UTerInventoryPlayerWidget::ApplyModuleSelection(UTerInventoryModuleLinkWidget* Link,
    UImage* Icon, bool bSelected)
{
    if (Link)
    {
        Link->SetSelected(bSelected);
    }
    if (Icon)
    {
        if (UMaterialInstanceDynamic* Material = Icon->GetDynamicMaterial())
        {
            Material->SetScalarParameterValue(TEXT("Selected"), bSelected ? 1.0f : 0.0f);
        }
    }
}

void UTerInventoryPlayerWidget::OnModulePhaseChanged_Implementation(ETerInventoryModulePhase Phase)
{
    ApplyModuleSelection(CharacterModuleLink, CharacterPhaseIcon, Phase == ETerInventoryModulePhase::Character);
    ApplyModuleSelection(WeaponModuleLink, WeaponPhaseIcon, Phase == ETerInventoryModulePhase::Weapon);
    ApplyModuleSelection(SugetModuleLink, SugetPhaseIcon, Phase == ETerInventoryModulePhase::Suget);
    ResetSocketSelection();
    if (MenuOwner.IsValid())
    {
        FGameplayTag Profile = OverviewCameraProfile;
        switch (Phase)
        {
        case ETerInventoryModulePhase::Character:
            Profile = EllyCameraProfile;
            break;
        case ETerInventoryModulePhase::Weapon:
            Profile = WeaponCameraProfile;
            break;
        case ETerInventoryModulePhase::Suget:
            Profile = SugetCameraProfile;
            break;
        default:
            break;
        }
        MenuOwner->SetInventoryCameraProfile(Profile);
    }
}

void UTerInventoryPlayerWidget::ApplyModuleLinkFrame(UTerInventoryModuleLinkWidget* Link,
    ETerInventoryModulePhase Phase)
{
    if (!Link)
    {
        return;
    }
    const FTerInventoryModuleDockFrame Frame = GetModuleLinkDockFrame(Phase);
    const FWidgetTransform Transform = Link->GetDockRenderTransform(ModuleSocketOverlay, Frame);
    if (Link->GetRenderTransform() != Transform)
    {
        Link->SetRenderTransform(Transform);
    }
    if (Link->GetRenderOpacity() != Frame.Opacity)
    {
        Link->SetRenderOpacity(Frame.Opacity);
    }
    if (Link->GetVisibility() != Frame.Visibility)
    {
        Link->SetVisibility(Frame.Visibility);
    }
    Link->SetDecorationsVisible(Frame.bDecorationsVisible);
}

void UTerInventoryPlayerWidget::OnModuleDockUpdated_Implementation()
{
    ApplyModuleLinkFrame(CharacterModuleLink, ETerInventoryModulePhase::Character);
    ApplyModuleLinkFrame(WeaponModuleLink, ETerInventoryModulePhase::Weapon);
    ApplyModuleLinkFrame(SugetModuleLink, ETerInventoryModulePhase::Suget);
    RefreshModuleSocketList();
}

void UTerInventoryPlayerWidget::RefreshModuleSocketList()
{
    const bool bShow = ShouldShowModuleSockets();
    if (bSocketListOpenRequested == bShow)
    {
        return;
    }
    bSocketListOpenRequested = bShow;
    if (!bShow)
    {
        PlayModuleSocketClose(ModuleSocketList);
        return;
    }
    if (ModuleSocketListBounds)
    {
        ModuleSocketListBounds->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }
    if (SocketListOverlay)
    {
        SocketListOverlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }
    if (ModuleSocketList)
    {
        ModuleSocketList->SetListItems(GetModuleSocketItems());
    }
    if (WGA_ModuleSocket_Open)
    {
        PlayAnimation(WGA_ModuleSocket_Open);
    }
}

void UTerInventoryPlayerWidget::OnModuleSocketCloseFinished_Implementation()
{
    if (bSocketListOpenRequested)
    {
        return;
    }
    if (SocketListOverlay)
    {
        SocketListOverlay->SetVisibility(ESlateVisibility::Collapsed);
    }
    CompleteModulePhaseSwitch();
}

void UTerInventoryPlayerWidget::ResetSocketSelection()
{
    bSelectingInventoryItem = false;
    if (EquipmentViewModel && EquipmentViewModel->bHasSelectedSlot)
    {
        EquipmentViewModel->ClearSelection();
    }
    if (WGA_SelectionBar_Appear)
    {
        StopAnimation(WGA_SelectionBar_Appear);
    }
    if (WGA_SelectionBar_Disappear)
    {
        StopAnimation(WGA_SelectionBar_Disappear);
    }
    bSelectionIndicatorPresented = false;
    bSelectionIndicatorMoving = false;
    bSelectionIndicatorTargetPending = false;
    SelectedSocketEntry.Reset();
    if (SocketSelectionIndicator)
    {
        SocketSelectionIndicator->SetVisibility(ESlateVisibility::Hidden);
    }
    if (ModuleSocketList)
    {
        ModuleSocketList->ClearSelection();
    }
}

void UTerInventoryPlayerWidget::SetEquipmentViewModel(UTerEquipmentViewModel* NewViewModel)
{
    EquipmentViewModel = NewViewModel;
}

bool UTerInventoryPlayerWidget::EquipSelectedInventoryItem(UObject* Item)
{
    UTerItemInstance* Instance = Cast<UTerItemInstance>(Item);
    if (!bSelectingInventoryItem || !Instance || !EquipmentViewModel || !EquipmentViewModel->bHasSelectedSlot
        || CurrentModulePhase != ETerInventoryModulePhase::Character || !ShouldShowModuleSockets())
    {
        return false;
    }
    for (const UTerItemEntryViewModel* Candidate : EquipmentViewModel->Candidates)
    {
        if (Candidate && Candidate->ItemInstance == Instance)
        {
            // 장착 수락과 비동기 로딩 완료는 구분한다. 소유권·전력·중복 검증은 기존 시스템이 맡는다.
            return EquipmentViewModel->Equip(EquipmentViewModel->SelectedSlot, Instance);
        }
    }
    return false;
}

void UTerInventoryPlayerWidget::HandleInventoryItemClicked(UObject* Item)
{
    EquipSelectedInventoryItem(Item);
}

bool UTerInventoryPlayerWidget::ReturnToSocketSelection()
{
    if (!bSelectingInventoryItem)
    {
        return false;
    }
    bSelectingInventoryItem = false;
    if (ModuleSocketList)
    {
        ModuleSocketList->SetUserFocus(GetOwningPlayer());
    }
    return true;
}

void UTerInventoryPlayerWidget::OnModuleSocketSelected_Implementation(int32 SocketIndex)
{
    if (!bSocketListOpenRequested || !ModuleSocketList || !ModuleSocketItems.IsValidIndex(SocketIndex))
    {
        return;
    }
    SelectedSocketEntry = ModuleSocketList->GetEntryWidgetFromItem<UTerInventoryModuleSocketEntryWidget>(
        ModuleSocketItems[SocketIndex]);
    bSelectionIndicatorTargetPending = SelectedSocketEntry.IsValid();
}

void UTerInventoryPlayerWidget::UpdateSelectionIndicator(float DeltaTime)
{
    if (!bSocketListOpenRequested || !SocketSelectionIndicator || !SocketListOverlay
        || !SelectedSocketEntry.IsValid()
        || DeltaTime <= 0.0f || (!bSelectionIndicatorTargetPending && !bSelectionIndicatorMoving))
    {
        return;
    }
    if (bSelectionIndicatorTargetPending)
    {
        const UWidget* Anchor = SelectedSocketEntry->GetSelectionAnchor();
        const FGeometry& AnchorGeometry = Anchor->GetCachedGeometry();
        const FGeometry& IndicatorGeometry = SocketSelectionIndicator->GetCachedGeometry();
        if (AnchorGeometry.GetLocalSize().IsNearlyZero())
        {
            return;
        }
        if (IndicatorGeometry.GetLocalSize().IsNearlyZero())
        {
            // Hidden 위젯은 Paint되지 않아 크기가 0이다. 투명하게 한 프레임 배치해 측정한다.
            SocketSelectionIndicator->SetRenderOpacity(0.0f);
            SocketSelectionIndicator->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            return;
        }
        const FGeometry& ParentGeometry = SocketListOverlay->GetCachedGeometry();
        const FVector2D AnchorPoint = ParentGeometry.AbsoluteToLocal(AnchorGeometry.LocalToAbsolute(
            FVector2D(0.0f, AnchorGeometry.GetLocalSize().Y * 0.5f)));
        const FVector2D IndicatorPoint = ParentGeometry.AbsoluteToLocal(IndicatorGeometry.LocalToAbsolute(
            FVector2D(0.0f, IndicatorGeometry.GetLocalSize().Y * 0.5f)));
        SelectionIndicatorTarget = SocketSelectionIndicator->GetRenderTransform().Translation
            + AnchorPoint - IndicatorPoint + SelectionIndicatorOffset;
        bSelectionIndicatorTargetPending = false;
        bSelectionIndicatorMoving = true;
        if (!bSelectionIndicatorPresented && SocketSelectionIndicator->GetRenderOpacity() <= 0.0f)
        {
            // 측정용으로 낮춘 불투명도만 Designer 값으로 되돌린다.
            SocketSelectionIndicator->SetRenderOpacity(
                CastChecked<UWidget>(SocketSelectionIndicator->GetArchetype())->GetRenderOpacity());
        }
        SocketSelectionIndicator->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        if (!bSelectionIndicatorPresented)
        {
            // 최초 표시만 블링크하고 이후 소켓 선택은 기존 위치 보간을 유지한다.
            bSelectionIndicatorPresented = true;
            if (WGA_SelectionBar_Appear)
            {
                PlayAnimation(WGA_SelectionBar_Appear);
            }
        }
    }
    const FVector2D Current = SocketSelectionIndicator->GetRenderTransform().Translation;
    const FVector2D Next = FMath::Vector2DInterpTo(Current, SelectionIndicatorTarget,
        DeltaTime, SelectionIndicatorInterpSpeed);
    bSelectionIndicatorMoving = FVector2D::Distance(Next, SelectionIndicatorTarget) > 0.25f;
    SocketSelectionIndicator->SetRenderTranslation(bSelectionIndicatorMoving ? Next : SelectionIndicatorTarget);
}
