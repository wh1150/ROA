#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Animation/WidgetAnimation.h"
#include "Components/ListView.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/PlayerController.h"
#include "Items/TerItemInstance.h"
#include "UI/FrontEnd/TerInventoryItemEntryWidget.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerStepSlider.h"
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
    if (EquipmentViewModel)
    {
        EquipmentViewModel->RemoveAllFieldValueChangedDelegates(this);
    }
    EquipmentViewModel = NewViewModel;
    if (!EquipmentViewModel)
    {
        PowerFillCurrent = 0.0f;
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

void UTerInventoryPlayerWidget::HandleEquipmentPowerChanged(UObject*, UE::FieldNotification::FFieldId)
{
    RefreshEquipmentPowerGauge();
}

void UTerInventoryPlayerWidget::RefreshEquipmentPowerGauge()
{
    static const FName GaugeName(TEXT("PowerUsageBar"));
    if (UTerStepSlider* Gauge = Cast<UTerStepSlider>(GetWidgetFromName(GaugeName)))
    {
        const float MaxPower = EquipmentViewModel ? EquipmentViewModel->MaxPower : 0.0f;
        const float UsedPower = EquipmentViewModel ? EquipmentViewModel->UsedPower : 0.0f;
        const bool bPreview = EquipmentViewModel && EquipmentViewModel->bHasPowerPreview
            && (!FMath::IsNearlyEqual(EquipmentViewModel->PreviewPower, UsedPower)
                || !FMath::IsNearlyEqual(PowerFillCurrent, EquipmentViewModel->PreviewPower));
        const float TargetPower = bPreview ? EquipmentViewModel->PreviewPower : UsedPower;
        Gauge->NumSteps = FMath::CeilToInt(FMath::Clamp(MaxPower / FMath::Max(PowerPerSegment, 0.01f), 1.0f, 100.0f));
        const float Ratio = MaxPower > 0.0f ? FMath::Clamp(UsedPower / MaxPower, 0.0f, 1.0f) : 0.0f;
        if (TargetPower != PowerFillTarget || !EquipmentViewModel)
        {
            PowerFillStart = PowerFillCurrent;
            PowerFillTarget = TargetPower;
            PowerFillElapsed = 0.0f;
            bPowerFillMoving = PowerFillDuration > 0.0f && !FMath::IsNearlyEqual(PowerFillCurrent, TargetPower);
            if (!bPowerFillMoving)
            {
                PowerFillCurrent = TargetPower;
            }
        }
        Gauge->SetStep(Gauge->ValueToStep(FMath::Lerp(Gauge->MinValue, Gauge->MaxValue, Ratio)));
        Gauge->SetDisplayPercent(MaxPower > 0.0f ? (bPreview ? Ratio : PowerFillCurrent / MaxPower) : 0.0f);
        if (EquipmentViewModel)
        {
            EquipmentViewModel->SetDisplayedPower(PowerFillCurrent);
            // --- 동일 전력으로 돌아오는 동안에는 이전 프리뷰 색상을 유지한다.
            if (!FMath::IsNearlyEqual(TargetPower, UsedPower))
            {
                PowerPreviewColor = TargetPower > UsedPower
                    ? EquipmentViewModel->PowerIncreaseColor : EquipmentViewModel->PowerDecreaseColor;
            }
            Gauge->SetGaugePreview(bPreview && MaxPower > 0.0f ? PowerFillCurrent / MaxPower : -1.0f,
                EquipmentViewModel->GetPowerFillColor(), PowerPreviewColor,
                TargetPower > MaxPower);
        }
        else
        {
            Gauge->SetGaugePreview(-1.0f, FLinearColor::White, FLinearColor::White, false);
        }
    }
}

void UTerInventoryPlayerWidget::UpdateEquipmentPowerGauge(float DeltaTime)
{
    if (!bPowerFillMoving)
    {
        return;
    }
    PowerFillElapsed += FMath::Max(0.0f, DeltaTime);
    const float Progress = PowerFillDuration > 0.0f ? FMath::Min(PowerFillElapsed / PowerFillDuration, 1.0f) : 1.0f;
    const float Alpha = Progress >= 1.0f ? 1.0f : (PowerFillCurve
        ? PowerFillCurve->GetFloatValue(Progress) : FMath::InterpEaseInOut(0.0f, 1.0f, Progress, 2.0f));
    PowerFillCurrent = FMath::Max(FMath::Lerp(PowerFillStart, PowerFillTarget, Alpha), 0.0f);
    bPowerFillMoving = Progress < 1.0f;
    if (UTerStepSlider* Gauge = Cast<UTerStepSlider>(GetWidgetFromName(TEXT("PowerUsageBar"))))
    {
        const float MaxPower = EquipmentViewModel ? EquipmentViewModel->MaxPower : 0.0f;
        const bool bPreview = EquipmentViewModel && EquipmentViewModel->bHasPowerPreview
            && (!FMath::IsNearlyEqual(EquipmentViewModel->PreviewPower, EquipmentViewModel->UsedPower)
                || !FMath::IsNearlyEqual(PowerFillCurrent, EquipmentViewModel->PreviewPower));
        Gauge->SetDisplayPercent(MaxPower > 0.0f
            ? (bPreview ? EquipmentViewModel->UsedPower : PowerFillCurrent) / MaxPower : 0.0f);
        if (EquipmentViewModel)
        {
            EquipmentViewModel->SetDisplayedPower(PowerFillCurrent);
            Gauge->SetGaugePreview(bPreview && MaxPower > 0.0f ? PowerFillCurrent / MaxPower : -1.0f,
                EquipmentViewModel->GetPowerFillColor(), PowerPreviewColor,
                PowerFillTarget > MaxPower);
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
    if (!InventoryList || PendingInventoryListOpacity.IsSet())
    {
        return;
    }
    PendingInventoryListOpacity = InventoryList->GetRenderOpacity();
    InventoryList->SetRenderOpacity(0.0f);
}

void UTerInventoryPlayerWidget::UpdateInventoryItemsEntrance()
{
    if (!InventoryList || InventoryList->IsRefreshPending()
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
    const TArray<UUserWidget*>& DisplayedEntries = InventoryList->GetDisplayedEntryWidgets();
    if (DisplayedEntries.IsEmpty() && InventoryList->GetNumItems() > 0)
    {
        return;
    }

    TArray<TPair<int32, UTerInventoryItemEntryWidget*>, TInlineAllocator<16>> OrderedEntries;
    for (UUserWidget* Widget : DisplayedEntries)
    {
        if (UTerInventoryItemEntryWidget* Entry = Cast<UTerInventoryItemEntryWidget>(Widget))
        {
            const int32 ItemIndex = InventoryList->GetIndexForItem(Entry->GetListItem());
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
    if (InventoryList && PendingInventoryListOpacity.IsSet())
    {
        InventoryList->SetRenderOpacity(PendingInventoryListOpacity.GetValue());
    }
    PendingInventoryListOpacity.Reset();
}

void UTerInventoryPlayerWidget::ClearInventorySelection()
{
    // --- 모듈 화면을 떠날 때 목록의 선택 표시와 정보 데이터도 함께 해제한다.
    if (InventoryList)
    {
        InventoryList->ClearSelection();
    }
    HandleInventoryBarSelectionChanged(nullptr);
    if (EquipmentViewModel && EquipmentViewModel->SelectedInventoryItem)
    {
        EquipmentViewModel->SelectInventoryItem(nullptr);
    }
}

// --- 목록 위의 선택 바 하나를 현재 선택 행에 맞춘다.
void UTerInventoryPlayerWidget::HandleInventoryBarSelectionChanged(UObject* Item)
{
    if (InventorySelectionBarItem.Get() == Item)
    {
        return;
    }

    const TOptional<FVector2D> PreviousPosition = InventorySelectionBarPosition;
    if (!Item && PreviousPosition.IsSet() && WGA_SelectionBar_Disappear)
    {
        InventorySelectionBarItem.Reset();
        InventorySelectionBarBlinkElapsed = 0.0f;
        bInventorySelectionBarAppearing = false;
        bInventorySelectionBarDisappearing = true;
        return;
    }
    ResetInventorySelectionBar();
    InventorySelectionBarItem = Item;
    if (Item)
    {
        InventorySelectionBarStart = PreviousPosition;
        InventorySelectionBarPosition = PreviousPosition;
        bInventorySelectionBarAppearing = !PreviousPosition.IsSet() && WGA_SelectionBar_Appear;
    }
}

void UTerInventoryPlayerWidget::HandleInventoryBarEntryReleased(UUserWidget& Entry)
{
    if (InventorySelectionBarEntry.Get() == &Entry && !bInventorySelectionBarDisappearing)
    {
        UObject* SelectedItem = InventorySelectionBarItem.Get();
        ResetInventorySelectionBar();
        InventorySelectionBarItem = SelectedItem;
    }
}

void UTerInventoryPlayerWidget::UpdateInventorySelectionBar(float DeltaTime)
{
    if (!InventorySelectionIndicator || !InventoryList)
    {
        return;
    }
    if (bInventorySelectionBarDisappearing)
    {
        InventorySelectionBarBlinkElapsed += DeltaTime;
        if (!WGA_SelectionBar_Disappear || InventorySelectionBarBlinkElapsed
            >= WGA_SelectionBar_Disappear->GetEndTime() - WGA_SelectionBar_Disappear->GetStartTime())
        {
            ResetInventorySelectionBar();
        }
        else
        {
            InventorySelectionIndicator->SetRenderOpacity(InventoryList->GetRenderOpacity() * GetInventorySelectionBlinkOpacity());
        }
        return;
    }
    if (!InventorySelectionBarItem.IsValid())
    {
        return;
    }

    UTerInventoryItemEntryWidget* Entry = InventoryList->GetEntryWidgetFromItem<UTerInventoryItemEntryWidget>(
        InventorySelectionBarItem.Get());
    const UWidget* Anchor = Entry ? Entry->GetSelectionAnchor() : nullptr;
    const UPanelWidget* Overlay = InventorySelectionIndicator->GetParent();
    if (!Anchor || !Overlay || Anchor->GetCachedGeometry().GetLocalSize().IsNearlyZero()
        || Overlay->GetCachedGeometry().GetLocalSize().IsNearlyZero())
    {
        InventorySelectionIndicator->SetVisibility(ESlateVisibility::Hidden);
        return;
    }

    InventorySelectionBarEntry = Entry;
    const FGeometry& OverlayGeometry = Overlay->GetCachedGeometry();
    const FGeometry& AnchorGeometry = Anchor->GetCachedGeometry();
    const FVector2D AnchorSize = AnchorGeometry.GetLocalSize();
    const FVector2D Top = OverlayGeometry.AbsoluteToLocal(AnchorGeometry.LocalToAbsolute(FVector2D::ZeroVector));
    const FVector2D Bottom = OverlayGeometry.AbsoluteToLocal(AnchorGeometry.LocalToAbsolute(AnchorSize));
    if (Bottom.Y <= 0.0 || Top.Y >= OverlayGeometry.GetLocalSize().Y)
    {
        InventorySelectionIndicator->SetVisibility(ESlateVisibility::Hidden);
        return;
    }

    // --- 프레임의 세로 중심을 바의 중심에 맞춘다. 목록 왼쪽 여백은 유지한다.
    const FVector2D AnchorCenter = OverlayGeometry.AbsoluteToLocal(
        AnchorGeometry.LocalToAbsolute(FVector2D(0.0, AnchorSize.Y * 0.5)));
    const FVector2D Target(0.0, AnchorCenter.Y - InventorySelectionIndicator->GetDesiredSize().Y * 0.5);
    const bool bWasVisible = InventorySelectionIndicator->IsVisible();
    FVector2D Position = Target;
    if (InventorySelectionBarStart.IsSet() && InventorySelectionBarElapsed < InventorySelectionMoveDuration)
    {
        const float Progress = InventorySelectionBarElapsed / InventorySelectionMoveDuration;
        const UCurveFloat* MoveCurve = InventorySelectionMoveCurve ? InventorySelectionMoveCurve.Get() : SocketSelectionMoveCurve.Get();
        const float Alpha = Progress <= 0.0f ? 0.0f : (MoveCurve
            ? MoveCurve->GetFloatValue(Progress) : FMath::InterpEaseOut(0.0f, 1.0f, Progress, 3.0f));
        Position = FMath::Lerp(InventorySelectionBarStart.GetValue(), Target, Alpha);
        InventorySelectionBarElapsed = FMath::Min(InventorySelectionBarElapsed + DeltaTime, InventorySelectionMoveDuration);
    }
    if (bWasVisible && bInventorySelectionBarAppearing && WGA_SelectionBar_Appear)
    {
        InventorySelectionBarBlinkElapsed += DeltaTime;
        bInventorySelectionBarAppearing = InventorySelectionBarBlinkElapsed
            < WGA_SelectionBar_Appear->GetEndTime() - WGA_SelectionBar_Appear->GetStartTime();
    }

    InventorySelectionBarPosition = Position;
    if (InventorySelectionIndicator->GetRenderTransform().Translation != Position)
    {
        InventorySelectionIndicator->SetRenderTranslation(Position);
    }
    const float Opacity = InventoryList->GetRenderOpacity() * Entry->GetRenderOpacity() * GetInventorySelectionBlinkOpacity();
    if (InventorySelectionIndicator->GetRenderOpacity() != Opacity)
    {
        InventorySelectionIndicator->SetRenderOpacity(Opacity);
    }
    if (!bWasVisible)
    {
        InventorySelectionIndicator->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
}

void UTerInventoryPlayerWidget::ResetInventorySelectionBar()
{
    if (InventorySelectionIndicator)
    {
        InventorySelectionIndicator->SetVisibility(ESlateVisibility::Hidden);
    }
    InventorySelectionBarEntry.Reset();
    InventorySelectionBarItem.Reset();
    InventorySelectionBarPosition.Reset();
    InventorySelectionBarStart.Reset();
    InventorySelectionBarElapsed = 0.0f;
    InventorySelectionBarBlinkElapsed = 0.0f;
    bInventorySelectionBarAppearing = false;
    bInventorySelectionBarDisappearing = false;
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
