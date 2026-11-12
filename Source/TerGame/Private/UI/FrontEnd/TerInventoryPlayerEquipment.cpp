#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Animation/WidgetAnimation.h"
#include "Components/ListView.h"
#include "GameFramework/PlayerController.h"
#include "Items/TerItemInstance.h"
#include "UI/FrontEnd/TerInventoryItemEntryWidget.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/Viewmodel/TerEquipmentViewModel.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"

// --- 장비 선택과 입력 포커스 -----------------------------

void UTerInventoryPlayerWidget::SetEquipmentViewModel(UTerEquipmentViewModel* NewViewModel)
{
    // 입력은 BP가 만든 소스를 공유하고 표시 갱신은 BP View Bindings에 맡긴다.
    if (EquipmentViewModel == NewViewModel)
    {
        return;
    }
    EquipmentViewModel = NewViewModel;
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
    if (WeaponModuleLink)
    {
        WeaponModuleLink->SetSelected(ActiveWeaponSlot == WeaponModuleLink->WeaponSlot);
    }
    if (GreatSwordModuleLink)
    {
        GreatSwordModuleLink->SetSelected(ActiveWeaponSlot == GreatSwordModuleLink->WeaponSlot);
    }
    if (EquipmentViewModel && EquipmentViewModel->SelectSlot(ActiveWeaponSlot))
    {
        SelectedModuleSocketIndex = ActiveWeaponSlot == TerEquipmentSlots::Katana ? 0 : 1;
        bSelectingInventoryItem = true;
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

bool UTerInventoryPlayerWidget::EquipSelectedInventoryItem(UObject* Item)
{
    const UTerItemEntryViewModel* Candidate = FindInventoryCandidate(Item);
    if (!Candidate)
    {
        return false;
    }
    EquipmentViewModel->SelectInventoryItem(Candidate->ItemInstance);
    // 장착 수락과 비동기 완료는 구분하며 소유권·전력·중복 검증은 기존 시스템에 맡긴다.
    return EquipmentViewModel->Equip(EquipmentViewModel->SelectedSlot, Candidate->ItemInstance);
}

bool UTerInventoryPlayerWidget::HandleInventoryItemConfirm(bool bIsRepeat)
{
    APlayerController* Player = GetOwningPlayer();
    if (!Player || !CommonListView_88 || PendingInventoryListOpacity.IsSet()
        || (!CommonListView_88->HasUserFocus(Player) && !CommonListView_88->HasUserFocusedDescendants(Player)))
    {
        return false;
    }
    UObject* Item = CommonListView_88->GetSelectedItem();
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
    if (!CommonListView_88)
    {
        return false;
    }
    const int32 ItemCount = CommonListView_88->GetNumItems();
    if (ItemCount == 0 || PendingInventoryListOpacity.IsSet() || CommonListView_88->IsRefreshPending()
        || (ModuleDockStage != EModuleDockStage::Overview && ModuleDockStage != EModuleDockStage::Focused))
    {
        return true;
    }

    const int32 CurrentIndex = CommonListView_88->GetIndexForItem(CommonListView_88->GetSelectedItem());
    const int32 NextIndex = CurrentIndex == INDEX_NONE ? (Direction > 0 ? 0 : ItemCount - 1)
        : FMath::Clamp(CurrentIndex + Direction, 0, ItemCount - 1);
    CommonListView_88->SetUserFocus(GetOwningPlayer());
    if (NextIndex == CurrentIndex)
    {
        return true;
    }
    UObject* Item = CommonListView_88->GetItemAt(NextIndex);
    CommonListView_88->SetSelectedItem(Item);
    CommonListView_88->ScrollIndexIntoView(NextIndex);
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

    TArray<UTerInventoryModuleLinkWidget*, TInlineAllocator<5>> Links;
    int32 CurrentIndex = INDEX_NONE;
    for (UTerInventoryModuleLinkWidget* Link : {CharacterModuleLink.Get(), WeaponModuleLink.Get(),
        GreatSwordModuleLink.Get(), BurstModuleLink.Get(), SugetModuleLink.Get()})
    {
        UWidget* Target = Link ? Link->GetNavigationFocusTarget() : nullptr;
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

// --- 목록을 가린 상태에서 새 모듈의 선택과 행 생성이 끝날 때까지 기다린다.
void UTerInventoryPlayerWidget::RequestInventoryItemsEntrance()
{
    if (!CommonListView_88 || PendingInventoryListOpacity.IsSet())
    {
        return;
    }
    PendingInventoryListOpacity = CommonListView_88->GetRenderOpacity();
    CommonListView_88->SetRenderOpacity(0.0f);
}

void UTerInventoryPlayerWidget::UpdateInventoryItemsEntrance()
{
    if (!CommonListView_88 || CommonListView_88->IsRefreshPending()
        || PendingDockPhase != ETerInventoryModulePhase::None
        || (ModuleDockStage != EModuleDockStage::Overview && ModuleDockStage != EModuleDockStage::Focused))
    {
        return;
    }
    if (ModuleDockStage == EModuleDockStage::Focused && ShouldShowModuleSockets() && ModuleSocketList
        && (!bSocketListOpenRequested
            || (SelectedModuleSocketIndex == INDEX_NONE && ModuleSocketList->GetNumItems() > 0)))
    {
        return;
    }
    const TArray<UUserWidget*>& DisplayedEntries = CommonListView_88->GetDisplayedEntryWidgets();
    if (DisplayedEntries.IsEmpty() && CommonListView_88->GetNumItems() > 0)
    {
        return;
    }

    TArray<TPair<int32, UTerInventoryItemEntryWidget*>, TInlineAllocator<16>> OrderedEntries;
    for (UUserWidget* Widget : DisplayedEntries)
    {
        if (UTerInventoryItemEntryWidget* Entry = Cast<UTerInventoryItemEntryWidget>(Widget))
        {
            const int32 ItemIndex = CommonListView_88->GetIndexForItem(Entry->GetListItem());
            if (ItemIndex != INDEX_NONE)
            {
                OrderedEntries.Emplace(ItemIndex, Entry);
            }
        }
    }
    OrderedEntries.Sort();
    for (int32 Index = 0; Index < OrderedEntries.Num(); ++Index)
    {
        OrderedEntries[Index].Value->PlayStaggeredItemEntrance(Index);
    }
    RestoreInventoryListOpacity();
}

void UTerInventoryPlayerWidget::RestoreInventoryListOpacity()
{
    if (CommonListView_88 && PendingInventoryListOpacity.IsSet())
    {
        CommonListView_88->SetRenderOpacity(PendingInventoryListOpacity.GetValue());
    }
    PendingInventoryListOpacity.Reset();
}

void UTerInventoryPlayerWidget::ClearInventorySelection()
{
    // --- 모듈 화면을 떠날 때 목록의 선택 표시와 정보 데이터도 함께 해제한다.
    if (CommonListView_88)
    {
        CommonListView_88->ClearSelection();
    }
    if (EquipmentViewModel && EquipmentViewModel->SelectedInventoryItem)
    {
        EquipmentViewModel->SelectInventoryItem(nullptr);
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
        return CommonListView_88;
    }
    if (bSocketListOpenRequested)
    {
        return ModuleSocketList;
    }
    return CurrentModulePhase == ETerInventoryModulePhase::None && CharacterModuleLink
        ? CharacterModuleLink->GetNavigationFocusTarget() : nullptr;
}

void UTerInventoryPlayerWidget::RequestNavigationFocus()
{
    bNavigationFocusPending = true;
}

void UTerInventoryPlayerWidget::FocusSocketList()
{
    if (CurrentModulePhase == ETerInventoryModulePhase::Weapon)
    {
        const UTerInventoryModuleLinkWidget* Link = ActiveWeaponSlot == TerEquipmentSlots::Katana
            ? WeaponModuleLink.Get() : GreatSwordModuleLink.Get();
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
            && PendingHoverSocketIndex == INDEX_NONE)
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
