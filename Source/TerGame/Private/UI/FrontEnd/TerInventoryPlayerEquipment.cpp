#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Animation/WidgetAnimation.h"
#include "Components/ListView.h"
#include "GameFramework/PlayerController.h"
#include "Items/TerItemInstance.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerElectronicGaugeWidget.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/Viewmodel/TerEquipmentViewModel.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"

// --- 장비 선택과 입력 포커스 -----------------------------

void UTerInventoryPlayerWidget::SetEquipmentViewModel(UTerEquipmentViewModel* NewViewModel)
{
    // 입력은 BP가 만든 소스를 공유하고 표시 갱신은 BP View Bindings에 맡긴다.
    // 화면별 아이템 분류 필터는 같은 ViewModel이 다시 들어와도 매번 적용한다(인벤토리/외형 화면이 오갈 때 남지 않게).
    if (NewViewModel)
    {
        NewViewModel->SetItemCategoryFilter(RequiredItemCategories, ExcludedItemCategories);
    }
    if (EquipmentViewModel == NewViewModel)
    {
        return;
    }
    if (EquipmentViewModel)
    {
        EquipmentViewModel->RemoveAllFieldValueChangedDelegates(this);
    }
    EquipmentViewModel = NewViewModel;
    if (WBP_ElectronicGauge)
    {
        WBP_ElectronicGauge->SetEquipmentViewModel(NewViewModel);
    }
    if (!EquipmentViewModel)
    {
        PowerFillCurrent = 0.0f;
        PowerFillStart = 0.0f;
        PowerFillTarget = 0.0f;
        PowerFillElapsed = 0.0f;
        PowerPreviewColor = FLinearColor::White;
        bPowerFillMoving = false;
    }
    if (EquipmentViewModel)
    {
        const auto Changed = INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
            this, &ThisClass::HandleEquipmentPowerChanged);
        EquipmentViewModel->AddFieldValueChangedDelegate(
            UTerEquipmentViewModel::FFieldNotificationClassDescriptor::UsedPower, Changed);
        EquipmentViewModel->AddFieldValueChangedDelegate(
            UTerEquipmentViewModel::FFieldNotificationClassDescriptor::MaxPower, Changed);
        EquipmentViewModel->AddFieldValueChangedDelegate(
            UTerEquipmentViewModel::FFieldNotificationClassDescriptor::PreviewPower, Changed);
        EquipmentViewModel->AddFieldValueChangedDelegate(
            UTerEquipmentViewModel::FFieldNotificationClassDescriptor::bHasPowerPreview, Changed);
        if (bConfirmUnequipsEquippedItem)
        {
            // --- 선택 후보·장착 아이템이 바뀌면 확인 키 안내(장착/해제)를 다시 정한다.
            const auto Selection = INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
                this, &ThisClass::HandleEquipmentSelectionChanged);
            EquipmentViewModel->AddFieldValueChangedDelegate(
                UTerEquipmentViewModel::FFieldNotificationClassDescriptor::SelectedInventoryItem, Selection);
            EquipmentViewModel->AddFieldValueChangedDelegate(
                UTerEquipmentViewModel::FFieldNotificationClassDescriptor::SelectedEquippedItem, Selection);
        }
    }
    RefreshEquipmentPowerGauge();
    RefreshWeaponSelection();
    if (NewViewModel && ModuleSocketItems.IsEmpty())
    {
        // --- 뷰모델이 목록보다 늦게 연결된 경우 열린 목록을 채운다.
        if (UListView* PreviewList = FindModulePreviewList(HoveredModulePhase))
        {
            PreviewList->SetListItems(BuildModuleSocketItems(HoveredModulePhase));
        }
        else if (bSocketListOpenRequested && ModuleSocketList)
        {
            ModuleSocketList->SetListItems(BuildModuleSocketItems(CurrentModulePhase));
        }
    }
}

void UTerInventoryPlayerWidget::RefreshWeaponSelection()
{
    if (CurrentModulePhase != ETerInventoryModulePhase::Weapon)
    {
        return;
    }
    int32 ActiveIndex = INDEX_NONE;
    const TArray<UTerInventoryModuleLinkWidget*, TInlineAllocator<8>> Links = GetModuleLinks(ETerInventoryModulePhase::Weapon);
    for (int32 Index = 0; Index < Links.Num(); ++Index)
    {
        const bool bActive = ActiveWeaponSlot == Links[Index]->WeaponSlot;
        Links[Index]->SetSelected(bActive);
        ActiveIndex = bActive ? Index : ActiveIndex;
    }
    const bool bSlotChanged = EquipmentViewModel && (!EquipmentViewModel->bHasSelectedSlot
        || EquipmentViewModel->SelectedSlot != ActiveWeaponSlot);
    if (EquipmentViewModel && EquipmentViewModel->SelectSlot(ActiveWeaponSlot))
    {
        SelectedModuleSocketIndex = FMath::Max(0, ActiveIndex);
        bSelectingInventoryItem = true;
        if (bSlotChanged)
        {
            SelectFirstInventoryRow();
        }
    }
}

const UTerItemEntryViewModel* UTerInventoryPlayerWidget::FindInventoryCandidate(UObject* Item) const
{
    const UTerItemEntryViewModel* Entry = Cast<UTerItemEntryViewModel>(Item);
    UTerItemInstance* Instance = Entry ? Entry->ItemInstance.Get() : Cast<UTerItemInstance>(Item);
    if (PendingInventoryListOpacity.IsSet() || !bSelectingInventoryItem || !Instance
        || !EquipmentViewModel || !EquipmentViewModel->bHasSelectedSlot
        || ModuleDockStage != EModuleDockStage::Focused)
    {
        return nullptr;
    }
    for (const UTerItemEntryViewModel* Candidate : EquipmentViewModel->Candidates)
    {
        if (Candidate && Candidate->ItemInstance == Instance)
        {
            return Candidate;
        }
    }
    return nullptr;
}

bool UTerInventoryPlayerWidget::IsUnequipCandidate(const UTerItemEntryViewModel* Candidate) const
{
    const UTerItemEntryViewModel* Equipped = EquipmentViewModel ? EquipmentViewModel->SelectedEquippedItem.Get() : nullptr;
    return bConfirmUnequipsEquippedItem && Candidate && Equipped && EquipmentViewModel->bHasSelectedSlot
        && Candidate->ItemInstance && Candidate->ItemInstance == Equipped->ItemInstance
        && EquipmentViewModel->CanUnequip(EquipmentViewModel->SelectedSlot);
}

void UTerInventoryPlayerWidget::RefreshConfirmHintLabel()
{
    if (!InventoryConfirmHint || CurrentModulePhase == ETerInventoryModulePhase::None)
    {
        return;
    }
    const bool bUnequip = EquipmentViewModel && IsUnequipCandidate(EquipmentViewModel->SelectedInventoryItem);
    InventoryConfirmHint->SetLabel(bUnequip ? NSLOCTEXT("TerInventory", "HintUnequip", "해제")
        : NSLOCTEXT("TerInventory", "HintEquip", "장착"));
}

void UTerInventoryPlayerWidget::HandleEquipmentSelectionChanged(UObject*, UE::FieldNotification::FFieldId)
{
    RefreshConfirmHintLabel();
}

bool UTerInventoryPlayerWidget::EquipSelectedInventoryItem(UObject* Item)
{
    const UTerItemEntryViewModel* Candidate = FindInventoryCandidate(Item);
    if (!Candidate)
    {
        return false;
    }
    if (IsUnequipCandidate(Candidate))
    {
        // 외형 화면: 장착 중인 아이템을 다시 확인하면 해제한다. 실제 검증(교체 전용 칸)은 장비 시스템이 한다.
        const bool bCleared = EquipmentViewModel->Unequip(EquipmentViewModel->SelectedSlot);
        RefreshConfirmHintLabel();
        return bCleared;
    }
    EquipmentViewModel->SelectInventoryItem(Candidate->ItemInstance);
    // 장착 수락과 비동기 완료는 구분하며 소유권·전력·중복 검증은 기존 시스템에 맡긴다.
    return EquipmentViewModel->Equip(EquipmentViewModel->SelectedSlot, Candidate->ItemInstance);
}

bool UTerInventoryPlayerWidget::HandleInventoryItemConfirm(bool bIsRepeat)
{
    APlayerController* Player = GetOwningPlayer();
    if (!Player || !InventoryList || PendingInventoryListOpacity.IsSet()
        || (!InventoryList->HasUserFocus(Player) && !InventoryList->HasUserFocusedDescendants(Player)))
    {
        return false;
    }
    UObject* Item = InventoryList->GetSelectedItem();
    if (!Item || (ModuleDockStage != EModuleDockStage::Overview && ModuleDockStage != EModuleDockStage::Focused))
    {
        return false;
    }
    if (!bIsRepeat)
    {
        if (ModuleDockStage == EModuleDockStage::Overview)
        {
            HandleInventoryItemClicked(Item);
        }
        else
        {
            EquipSelectedInventoryItem(Item);
        }
    }
    return true;
}

bool UTerInventoryPlayerWidget::MoveInventorySelection(int32 Direction)
{
    if (!InventoryList)
    {
        return false;
    }
    const int32 ItemCount = InventoryList->GetNumItems();
    if (ItemCount == 0 || PendingInventoryListOpacity.IsSet() || InventoryList->IsRefreshPending()
        || (ModuleDockStage != EModuleDockStage::Overview && ModuleDockStage != EModuleDockStage::Focused))
    {
        return true;
    }

    const int32 CurrentIndex = InventoryList->GetIndexForItem(InventoryList->GetSelectedItem());
    const int32 NextIndex = CurrentIndex == INDEX_NONE ? (Direction > 0 ? 0 : ItemCount - 1)
        : FMath::Clamp(CurrentIndex + Direction, 0, ItemCount - 1);
    InventoryList->SetUserFocus(GetOwningPlayer());
    if (NextIndex == CurrentIndex)
    {
        return true;
    }
    UObject* Item = InventoryList->GetItemAt(NextIndex);
    InventoryList->SetSelectedItem(Item);
    InventoryList->ScrollIndexIntoView(NextIndex);
    if (ModuleDockStage == EModuleDockStage::Overview)
    {
        HandleInventoryItemClicked(Item);
    }
    else if (const UTerItemEntryViewModel* Candidate = FindInventoryCandidate(Item))
    {
        EquipmentViewModel->SelectInventoryItem(Candidate->ItemInstance);
    }
    return true;
}

bool UTerInventoryPlayerWidget::MoveOverviewModuleSelection(int32 Direction)
{
    if (CurrentModulePhase != ETerInventoryModulePhase::None)
    {
        return false;
    }
    APlayerController* Player = GetOwningPlayer();
    if (ModuleDockStage != EModuleDockStage::Overview || !Player)
    {
        return true;
    }

    TArray<UTerInventoryModuleLinkWidget*, TInlineAllocator<8>> Links;
    int32 CurrentIndex = INDEX_NONE;
    for (UTerInventoryModuleLinkWidget* Link : GetModuleLinks())
    {
        UWidget* Target = Link->GetNavigationFocusTarget();
        if (Target && Target->IsVisible() && Target->GetIsEnabled())
        {
            if (Target->HasUserFocus(Player))
            {
                CurrentIndex = Links.Num();
            }
            Links.Add(Link);
        }
    }
    if (Links.IsEmpty())
    {
        return true;
    }
    const int32 NextIndex = CurrentIndex == INDEX_NONE ? (Direction > 0 ? 0 : Links.Num() - 1)
        : (CurrentIndex + Direction + Links.Num()) % Links.Num();
    ClearInventorySelection();
    for (int32 Index = 0; Index < Links.Num(); ++Index)
    {
        Links[Index]->SetNavigationHighlighted(Index == NextIndex);
    }
    Links[NextIndex]->GetNavigationFocusTarget()->SetUserFocus(Player);
    bNavigationFocusPending = false;
    return true;
}

void UTerInventoryPlayerWidget::HandleInventoryItemClicked(UObject* Item)
{
    if (PendingInventoryListOpacity.IsSet())
    {
        return;
    }
    // --- 전신 인벤토리에서는 소켓 선택 없이 장비 정보를 미리 볼 수 있다.
    if (ModuleDockStage == EModuleDockStage::Overview && EquipmentViewModel)
    {
        const UTerItemEntryViewModel* Entry = Cast<UTerItemEntryViewModel>(Item);
        UTerItemInstance* Instance = Entry ? Entry->ItemInstance.Get() : Cast<UTerItemInstance>(Item);
        if (Instance)
        {
            EquipmentViewModel->SelectInventoryItem(Instance);
        }
        return;
    }
    const UTerItemEntryViewModel* Candidate = FindInventoryCandidate(Item);
    if (!Candidate)
    {
        return;
    }
    // 첫 클릭은 정보 미리보기만 갱신하고 같은 후보를 다시 클릭했을 때 장착한다.
    if (EquipmentViewModel->SelectedInventoryItem == Candidate)
    {
        EquipSelectedInventoryItem(Item);
    }
    else
    {
        EquipmentViewModel->SelectInventoryItem(Candidate->ItemInstance);
    }
}

void UTerInventoryPlayerWidget::ResetSocketSelection()
{
    bSelectingInventoryItem = false;
    bSocketFocusPending = false;
    if (EquipmentViewModel && EquipmentViewModel->bHasSelectedSlot)
    {
        EquipmentViewModel->ClearSlotSelection();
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

UWidget* UTerInventoryPlayerWidget::GetNavigationFocusTarget() const
{
    if (bSelectingInventoryItem)
    {
        return InventoryList;
    }
    if (bSocketListOpenRequested)
    {
        return ModuleSocketList;
    }
    if (CurrentModulePhase != ETerInventoryModulePhase::None)
    {
        return nullptr;
    }
    const TArray<UTerInventoryModuleLinkWidget*, TInlineAllocator<8>> Links = GetModuleLinks();
    return Links.IsEmpty() ? nullptr : Links[0]->GetNavigationFocusTarget();
}

void UTerInventoryPlayerWidget::RequestNavigationFocus()
{
    bNavigationFocusPending = true;
}

void UTerInventoryPlayerWidget::FocusSocketList()
{
    if (CurrentModulePhase == ETerInventoryModulePhase::Weapon)
    {
        const UTerInventoryModuleLinkWidget* Link = FindWeaponLink(0);
        if (Link && Link->GetNavigationFocusTarget())
        {
            Link->GetNavigationFocusTarget()->SetUserFocus(GetOwningPlayer());
        }
        return;
    }
    if (ModuleSocketList && ModuleSocketList->GetNumItems() > 0)
    {
        ModuleSocketList->SetUserFocus(GetOwningPlayer());
        ModuleSocketList->NavigateToIndex(SelectedModuleSocketIndex != INDEX_NONE ? SelectedModuleSocketIndex : 0);
    }
}

void UTerInventoryPlayerWidget::UpdatePendingSocketFocus()
{
    if (bSocketFocusPending && bSocketListOpenRequested && ModuleSocketList
        && !ModuleSocketList->GetDisplayedEntryWidgets().IsEmpty())
    {
        SelectInitialModuleSocket();
        if (bSocketFocusPending && SelectedModuleSocketIndex != INDEX_NONE
            && PendingHoverSocketIndex == INDEX_NONE && !PendingInventoryEntrySlot.IsValid())
        {
            bSocketFocusPending = false;
            FocusSocketList();
        }
    }
    if (bNavigationFocusPending && MenuOwner.IsValid() && MenuOwner->IsActivated())
    {
        if (UWidget* Target = GetNavigationFocusTarget(); Target && Target->GetCachedWidget().IsValid())
        {
            // 생성/진입 연출과 CommonUI 활성화 순서로 실패하면 준비된 다음 프레임에 다시 시도한다.
            Target->SetUserFocus(GetOwningPlayer());
            if (Target->HasUserFocus(GetOwningPlayer()) || Target->HasUserFocusedDescendants(GetOwningPlayer()))
            {
                bNavigationFocusPending = false;
            }
        }
    }
}
