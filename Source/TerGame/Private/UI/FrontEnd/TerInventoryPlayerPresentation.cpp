#include "UI/FrontEnd/TerInventoryPlayerWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerInventorySocketWidget.h"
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
    if (Phase == ETerInventoryModulePhase::None && CharacterModuleLink)
    {
        RequestNavigationFocus();
    }
}

UWidget* UTerInventoryPlayerWidget::GetNavigationFocusTarget() const
{
    if (bSelectingInventoryItem) return CommonListView_88;
    if (bSocketListOpenRequested) return ModuleSocketList;
    return CurrentModulePhase == ETerInventoryModulePhase::None && CharacterModuleLink
        ? CharacterModuleLink->GetNavigationFocusTarget() : nullptr;
}

void UTerInventoryPlayerWidget::RequestNavigationFocus()
{
    bNavigationFocusPending = true;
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
        bSocketFocusPending = true;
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
    bSocketFocusPending = false;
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
    // 입력은 BP가 만든 소스를 공유하고 표시 갱신은 BP View Bindings에 맡긴다.
    EquipmentViewModel = NewViewModel;
}

void UTerInventoryPlayerWidget::FocusSocketList()
{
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
        bSocketFocusPending = false;
        FocusSocketList();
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

const UTerItemEntryViewModel* UTerInventoryPlayerWidget::FindInventoryCandidate(UObject* Item) const
{
    const UTerItemEntryViewModel* Entry = Cast<UTerItemEntryViewModel>(Item);
    UTerItemInstance* Instance = Entry ? Entry->ItemInstance.Get() : Cast<UTerItemInstance>(Item);
    if (!bSelectingInventoryItem || !Instance || !EquipmentViewModel || !EquipmentViewModel->bHasSelectedSlot
        || CurrentModulePhase != ETerInventoryModulePhase::Character || !ShouldShowModuleSockets())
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

void UTerInventoryPlayerWidget::HandleInventoryItemClicked(UObject* Item)
{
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

bool UTerInventoryPlayerWidget::ReturnToSocketSelection()
{
    if (!bSelectingInventoryItem)
    {
        return false;
    }
    bSelectingInventoryItem = false;
    if (EquipmentViewModel)
    {
        EquipmentViewModel->SelectInventoryItem(nullptr);
    }
    FocusSocketList();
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
        // 회전된 세로 브러시도 시각 영역의 상하/좌우 기준으로 정렬한다. 크기·회전은 BP가 소유한다.
        FBox2D AnchorBounds(ForceInit);
        FBox2D IndicatorBounds(ForceInit);
        const FVector2D Corners[] = { FVector2D(0, 0), FVector2D(1, 0), FVector2D(0, 1), FVector2D(1, 1) };
        for (const FVector2D& Corner : Corners)
        {
            AnchorBounds += ParentGeometry.AbsoluteToLocal(AnchorGeometry.LocalToAbsolute(
                AnchorGeometry.GetLocalSize() * Corner));
            IndicatorBounds += ParentGeometry.AbsoluteToLocal(IndicatorGeometry.LocalToAbsolute(
                IndicatorGeometry.GetLocalSize() * Corner));
        }
        const FVector2D AnchorPoint = AnchorBounds.Min + AnchorBounds.GetSize() * SelectionAnchorAlignment;
        const FVector2D IndicatorPoint = IndicatorBounds.Min
            + IndicatorBounds.GetSize() * SelectionIndicatorAlignment;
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
