#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Animation/WidgetAnimation.h"
#include "Components/ListView.h"
#include "Curves/CurveFloat.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/Viewmodel/TerEquipmentViewModel.h"
#include "UI/Viewmodel/TerEquipmentSlotViewModel.h"

// --- 소켓 데이터와 목록 연출 -----------------------------

TArray<UObject*> UTerInventoryPlayerWidget::GetModuleSocketItems()
{
    return BuildModuleSocketItems(CurrentModulePhase);
}

namespace TerInventoryPlayerSocketsPrivate
{
    TConstArrayView<FGameplayTag> GetEquipmentSlotTypes(ETerInventoryModulePhase Phase)
    {
        static const FGameplayTag CharacterSlots[] =
        {
            TerEquipmentSlotTags::CharacterModule_Head,
            TerEquipmentSlotTags::CharacterModule_Torso,
            TerEquipmentSlotTags::CharacterModule_Arm,
            TerEquipmentSlotTags::CharacterModule_Leg
        };
        static const FGameplayTag BurstSlots[] =
        {
            TerEquipmentSlotTags::BurstModule,
            TerEquipmentSlotTags::BurstModule,
            TerEquipmentSlotTags::BurstModule,
            TerEquipmentSlotTags::BurstModule
        };

        switch (Phase)
        {
        case ETerInventoryModulePhase::Character:
            return MakeArrayView(CharacterSlots);
        case ETerInventoryModulePhase::Burst:
            return MakeArrayView(BurstSlots);
        case ETerInventoryModulePhase::AppearanceSkeletal:
            return TerEquipmentSlotTags::AppearanceSkeletalSlots();
        case ETerInventoryModulePhase::AppearanceStatic:
            return TerEquipmentSlotTags::AppearanceStaticSlots();
        default:
            return {};
        }
    }
}

void UTerInventoryPlayerWidget::ApplyInventoryEntrySlot(FGameplayTag EntrySlot)
{
    using TerInventoryPlayerSocketsPrivate::GetEquipmentSlotTypes;

    ETerInventoryModulePhase EntryPhase = ETerInventoryModulePhase::None;
    if (GetEquipmentSlotTypes(ETerInventoryModulePhase::Character).Contains(EntrySlot))
    {
        EntryPhase = ETerInventoryModulePhase::Character;
    }
    else if (GetEquipmentSlotTypes(ETerInventoryModulePhase::Burst).Contains(EntrySlot))
    {
        EntryPhase = ETerInventoryModulePhase::Burst;
    }
    else
    {
        if (UTerInventoryScreen* Screen = MenuOwner.Get())
        {
            Screen->ReportTutorialInventoryEntry(false);
        }
        return;
    }

    SelectModulePhase(EntryPhase);
    PendingInventoryEntrySlot = EntrySlot;
    if (CurrentModulePhase == EntryPhase && bSocketListOpenRequested && ShouldShowModuleSockets())
    {
        bSocketFocusPending = true;
        SelectInitialModuleSocket();
    }
}

TArray<UObject*> UTerInventoryPlayerWidget::BuildModuleSocketItems(ETerInventoryModulePhase Phase)
{
    ModuleSocketItems.Reset();
    // --- 그룹의 엔트리 수만큼만 만든다. -1은 전체이며 0이면 목록 자체를 사용하지 않는다.
    const int32 ModuleIndex = FindModuleListIndex(Phase);
    const int32 EntryLimit = ModuleIndex != INDEX_NONE && ModuleLinks[ModuleIndex]->ListEntryCount >= 0
        ? ModuleLinks[ModuleIndex]->ListEntryCount : MAX_int32;
    static const FText NumberedSlotLabels[] = { INVTEXT("I"), INVTEXT("II"), INVTEXT("III"), INVTEXT("IV") };
    const TConstArrayView<FGameplayTag> SlotTypes = TerInventoryPlayerSocketsPrivate::GetEquipmentSlotTypes(Phase);
    const TArray<FTerInventoryModuleSocketDefinition>* Definitions = nullptr;
    switch (Phase)
    {
    case ETerInventoryModulePhase::Character:
        Definitions = &CharacterModuleSockets;
        break;
    case ETerInventoryModulePhase::Weapon:
        return {};
    case ETerInventoryModulePhase::Burst:
        // 기존 WBP에 저장된 버스트 외형 값을 그대로 사용한다.
        Definitions = &WeaponModuleSockets;
        break;
    case ETerInventoryModulePhase::Suget:
        Definitions = &SugetModuleSockets;
        break;
    case ETerInventoryModulePhase::AppearanceSkeletal:
        Definitions = &AppearanceSkeletalSockets;
        break;
    case ETerInventoryModulePhase::AppearanceStatic:
        Definitions = &AppearanceStaticSockets;
        break;
    default:
        break;
    }
    if (!SlotTypes.IsEmpty())
    {
        TArray<UObject*> Result;
        if (!EquipmentViewModel)
        {
            return Result;
        }
        Result.Reserve(SlotTypes.Num());
        ModuleSocketItems.Reserve(SlotTypes.Num());
        for (int32 Index = 0; Index < SlotTypes.Num() && Result.Num() < EntryLimit; ++Index)
        {
            const FTerEquipmentSlot EquipmentSlot(SlotTypes[Index], Phase == ETerInventoryModulePhase::Burst ? Index : 0);
            UTerEquipmentSlotViewModel* View = EquipmentViewModel->FindSlot(EquipmentSlot);
            if (!View)
            {
                continue;
            }
            UTerInventoryModuleSocketItem* Item = NewObject<UTerInventoryModuleSocketItem>(this);
            if (Definitions && Definitions->IsValidIndex(Index))
            {
                Item->Definition = (*Definitions)[Index];
            }
            Item->Definition.Label = Phase == ETerInventoryModulePhase::Burst
                ? NumberedSlotLabels[Index] : View->DisplayName;
            Item->EquipmentSlot = View->Slot;
            Item->SlotViewModel = View;
            Item->SocketIndex = Result.Num();
            ModuleSocketItems.Add(Item);
            Result.Add(Item);
        }
        return Result;
    }
    TArray<UObject*> Result;
    if (!Definitions)
    {
        return Result;
    }
    Result.Reserve(Definitions->Num());
    ModuleSocketItems.Reserve(Definitions->Num());
    for (const FTerInventoryModuleSocketDefinition& Definition : *Definitions)
    {
        if (Result.Num() >= EntryLimit)
        {
            break;
        }
        UTerInventoryModuleSocketItem* Item = NewObject<UTerInventoryModuleSocketItem>(this);
        Item->Definition = Definition;
        Item->SocketIndex = Result.Num();
        if (Phase == ETerInventoryModulePhase::Suget && Item->SocketIndex < UE_ARRAY_COUNT(NumberedSlotLabels))
        {
            Item->Definition.Label = NumberedSlotLabels[Item->SocketIndex];
        }
        const int32 AdditionalSlotCount = FMath::Max(0, Definition.AdditionalModuleSlots);
        Item->AdditionalSlots.Reserve(AdditionalSlotCount);
        for (int32 Index = 0; Index < AdditionalSlotCount; ++Index)
        {
            Item->AdditionalSlots.Add(NewObject<UTerInventoryAdditionalModuleSlotItem>(Item));
        }
        ModuleSocketItems.Add(Item);
        Result.Add(Item);
    }
    return Result;
}

// --- 전신 미리보기와 상세 목록에서 같은 소켓 프로필을 사용한다. -----------------------------
FGameplayTag UTerInventoryPlayerWidget::ResolveCharacterSocketCameraProfile(FGameplayTag SlotType) const
{
    const FGameplayTag* Profile = SocketCameraProfiles.Find(SlotType);
    return Profile && Profile->IsValid() ? *Profile : EllyCameraProfile;
}

void UTerInventoryPlayerWidget::SelectModuleSocket(UObject* Item)
{
    const UTerInventoryModuleSocketItem* Socket = Cast<UTerInventoryModuleSocketItem>(Item);
    const UListView* PreviewList = FindModulePreviewList(HoveredModulePhase);
    const bool bPreviewItem = PreviewList && PreviewList->GetListItems().Contains(Item);
    if (!Socket || (!ModuleSocketItems.Contains(Socket) && !bPreviewItem))
    {
        return;
    }
    if (bPreviewItem)
    {
        const ETerInventoryModulePhase Phase = HoveredModulePhase;
        const int32 Index = Socket->SocketIndex;
        if (ModuleDockStage == EModuleDockStage::Overview)
        {
            const FGameplayTag CameraProfile = IsTerInventoryCharacterLikePhase(Phase)
                ? ResolveCharacterSocketCameraProfile(Socket->EquipmentSlot.SlotType) : FGameplayTag();
            const TGuardValue<FGameplayTag> ScopedCameraProfile(PreviewSocketCameraProfile, CameraProfile);
            SelectModulePhase(Phase);
        }
        PendingHoverSocketIndex = Index;
        return;
    }
    if (!ShouldShowModuleSockets()) return;
    if (Socket->SocketIndex != SelectedModuleSocketIndex)
    {
        if (Socket->EquipmentSlot.IsValid()
            && (!EquipmentViewModel || !EquipmentViewModel->SelectSlot(Socket->EquipmentSlot)))
        {
            return;
        }
        SelectedModuleSocketIndex = Socket->SocketIndex;
        if (IsTerInventoryCharacterLikePhase(CurrentModulePhase) && MenuOwner.IsValid())
        {
            MenuOwner->SetInventoryCameraProfile(ResolveCharacterSocketCameraProfile(Socket->EquipmentSlot.SlotType));
        }
        OnModuleSocketSelected(SelectedModuleSocketIndex);
        SelectFirstInventoryRow();
    }
    if (Socket->EquipmentSlot.IsValid() && InventoryList)
    {
        // 같은 부위를 다시 눌러도 선택 연출은 재시작하지 않고 아이템 선택 단계에 재진입한다.
        bSelectingInventoryItem = true;
        bSocketFocusPending = false;
        InventoryList->SetUserFocus(GetOwningPlayer());
        if (InventoryList->GetNumItems() > 0)
        {
            InventoryList->NavigateToIndex(0);
        }
    }
}

bool UTerInventoryPlayerWidget::MoveSocketSelection(int32 Direction)
{
    if (CurrentModulePhase == ETerInventoryModulePhase::None)
    {
        return false;
    }
    if (ModuleDockStage != EModuleDockStage::Focused)
    {
        return true;
    }
    if (CurrentModulePhase == ETerInventoryModulePhase::Weapon)
    {
        UTerInventoryModuleLinkWidget* Target = FindWeaponLink(Direction < 0 ? -1 : 1);
        if (Target && ActiveWeaponSlot != Target->WeaponSlot)
        {
            HandleModuleLinkClicked(Target);
        }
        return true;
    }
    if (!bSocketListOpenRequested || !ModuleSocketList || ModuleSocketItems.IsEmpty())
    {
        return true;
    }

    const int32 NextIndex = FMath::Clamp(SelectedModuleSocketIndex + Direction, 0, ModuleSocketItems.Num() - 1);
    if (NextIndex != SelectedModuleSocketIndex)
    {
        UObject* Item = ModuleSocketItems[NextIndex];
        SelectModuleSocket(Item);
        if (SelectedModuleSocketIndex == NextIndex)
        {
            ModuleSocketList->SetSelectedItem(Item);
            ModuleSocketList->ScrollIndexIntoView(NextIndex);
        }
    }
    return true;
}

void UTerInventoryPlayerWidget::PrepareModuleSocketLayout()
{
    if (PreparedSocketPhase == CurrentModulePhase || CurrentModulePhase == ETerInventoryModulePhase::None)
    {
        return;
    }
    PreparedSocketPhase = CurrentModulePhase;
    bDockLayoutPending = true;
    bSocketListContinuesPreview = false;
    // --- 도킹 목록은 그룹의 호버 목록과 같은 위젯이다. 목록이 없는 그룹은 해칭 아이콘만 이동한다.
    ModuleSocketList = FindModulePreviewList(CurrentModulePhase);
    if (!ModuleSocketList)
    {
        return;
    }
    bSocketListContinuesPreview = HoveredModulePhase == CurrentModulePhase && ModuleSocketList->GetNumItems() > 0;
    if (bSocketListContinuesPreview)
    {
        // --- 페이즈 선택에서 비운 소켓 목록을 표시 중인 호버 항목으로 다시 채운다.
        ModuleSocketItems.Reset();
        for (UObject* Item : ModuleSocketList->GetListItems())
        {
            if (UTerInventoryModuleSocketItem* Socket = Cast<UTerInventoryModuleSocketItem>(Item))
            {
                ModuleSocketItems.Add(Socket);
            }
        }
    }
    else
    {
        // --- 가상화 목록도 미리 배치하되 등장 전에는 렌더와 입력을 가린다.
        CancelClosingModulePreview(ModuleSocketList);
        ModuleSocketList->SetListItems(BuildModuleSocketItems(CurrentModulePhase));
        ModuleSocketList->SetVisibility(ESlateVisibility::HitTestInvisible);
        ModuleSocketList->SetRenderOpacity(0.0f);
    }
    ForceLayoutPrepass();
}

void UTerInventoryPlayerWidget::RefreshModuleSocketList()
{
    const bool bShow = ShouldShowModuleSockets() && !bDockLayoutPending;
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
    const bool bContinuePreview = bSocketListContinuesPreview;
    if (HoveredModulePhase == CurrentModulePhase)
    {
        // --- 호버 목록이 그대로 도킹 목록이 된다. 목록은 유지하고 호버 상태만 해제한다. 이어받은 항목이 있으면 재등장을 생략한다.
        HoveredModulePhase = ETerInventoryModulePhase::None;
        HoveredModuleLink.Reset();
        HoverCloseRemaining = -1.0f;
    }
    ModuleSocketCloseRemaining = -1.0f;
    if (ModuleSocketList)
    {
        ModuleSocketList->SetRenderOpacity(1.0f);
        ModuleSocketList->SetVisibility(ESlateVisibility::Visible);
        for (UUserWidget* Widget : ModuleSocketList->GetDisplayedEntryWidgets())
        {
            if (UTerInventoryModuleSocketEntryWidget* Entry = Cast<UTerInventoryModuleSocketEntryWidget>(Widget);
                Entry && !bContinuePreview)
            {
                Entry->PlaySocketOpen();
            }
        }
        bSocketFocusPending = true;
    }
    if (WGA_ModuleSocket_Open && !bContinuePreview)
    {
        PlayAnimation(WGA_ModuleSocket_Open);
    }
    SelectInitialModuleSocket();
}

void UTerInventoryPlayerWidget::SelectInitialModuleSocket()
{
    if (!bSocketListOpenRequested || !ModuleSocketList || !ShouldShowModuleSockets())
    {
        return;
    }
    // --- 딥링크 슬롯, 미리보기에서 누른 소켓, 첫 칸 순으로 선택한다.
    int32 Index = PendingHoverSocketIndex;
    const FGameplayTag EntrySlot = PendingInventoryEntrySlot;
    if (EntrySlot.IsValid())
    {
        if (ModuleSocketItems.IsEmpty())
        {
            return;
        }

        Index = ModuleSocketItems.IndexOfByPredicate([EntrySlot](const UTerInventoryModuleSocketItem* Item)
        {
            return Item && Item->EquipmentSlot.SlotType == EntrySlot;
        });
        if (Index == INDEX_NONE)
        {
            PendingInventoryEntrySlot = FGameplayTag();
            if (UTerInventoryScreen* Screen = MenuOwner.Get())
            {
                Screen->ReportTutorialInventoryEntry(false);
            }
            Index = PendingHoverSocketIndex;
        }
    }
    if (Index == INDEX_NONE && SelectedModuleSocketIndex == INDEX_NONE)
    {
        Index = 0;
    }
    if (!ModuleSocketItems.IsValidIndex(Index))
    {
        return;
    }
    UTerInventoryModuleSocketItem* Item = ModuleSocketItems[Index];
    if (!ModuleSocketList->GetEntryWidgetFromItem<UTerInventoryModuleSocketEntryWidget>(Item))
    {
        // --- 가상화된 엔트리가 준비된 뒤 포커스 갱신 단계에서 다시 시도한다.
        ModuleSocketList->NavigateToIndex(Index);
        return;
    }
    PendingInventoryEntrySlot = FGameplayTag();
    PendingHoverSocketIndex = INDEX_NONE;
    const bool bRequestedEntry = EntrySlot.IsValid() && Item->EquipmentSlot.SlotType == EntrySlot;
    SelectModuleSocket(Item);
    if (SelectedModuleSocketIndex == Index)
    {
        ModuleSocketList->SetSelectedItem(Item);
    }
    if (UTerInventoryScreen* Screen = bRequestedEntry ? MenuOwner.Get() : nullptr)
    {
        if (SelectedModuleSocketIndex != Index)
        {
            Screen->ReportTutorialInventoryEntry(false);
            return;
        }

        FGameplayTag ProfileTag = WeaponCameraProfile;
        if (CurrentModulePhase == ETerInventoryModulePhase::Character)
        {
            ProfileTag = ResolveCharacterSocketCameraProfile(EntrySlot);
        }
        Screen->WaitForTutorialInventoryCamera(ProfileTag);
    }
}

void UTerInventoryPlayerWidget::PlayModuleSocketClose(UListView* SocketList)
{
    bSelectingInventoryItem = false;
    bSocketFocusPending = false;
    if (EquipmentViewModel && EquipmentViewModel->bHasSelectedSlot)
    {
        EquipmentViewModel->ClearSlotSelection();
    }
    float EndTime = 0.0f;
    if (bSelectionIndicatorPresented && WGA_SelectionBar_Disappear)
    {
        if (WGA_SelectionBar_Appear)
        {
            StopAnimation(WGA_SelectionBar_Appear);
        }
        PlayAnimation(WGA_SelectionBar_Disappear);
        EndTime = WGA_SelectionBar_Disappear->GetEndTime()
            - WGA_SelectionBar_Disappear->GetStartTime();
    }
    ModuleSocketCloseRemaining = FMath::Max(EndTime, PlaySocketEntriesClose(SocketList));
}

float UTerInventoryPlayerWidget::PlaySocketEntriesClose(UListView* List)
{
    float EndTime = 0.0f;
    if (List)
    {
        for (UUserWidget* Entry : List->GetDisplayedEntryWidgets())
        {
            if (UTerInventoryModuleSocketEntryWidget* SocketEntry =
                Cast<UTerInventoryModuleSocketEntryWidget>(Entry))
            {
                SocketEntry->PlaySocketClose();
                EndTime = FMath::Max(EndTime, SocketEntry->GetSocketCloseEndTime());
            }
        }
    }
    return EndTime;
}

void UTerInventoryPlayerWidget::UpdateModuleSocketClose(float DeltaTime)
{
    if (ModuleSocketCloseRemaining < 0.0f)
    {
        return;
    }
    ModuleSocketCloseRemaining -= DeltaTime;
    if (ModuleSocketCloseRemaining < 0.0f)
    {
        // BP 콜백이 새 Close를 요청할 수 있으므로 완료 상태를 먼저 확정한다.
        ModuleSocketCloseRemaining = -1.0f;
        OnModuleSocketCloseFinished();
    }
}

void UTerInventoryPlayerWidget::OnModuleSocketCloseFinished_Implementation()
{
    if (bSocketListOpenRequested)
    {
        return;
    }
    ResetModulePreviewList(ModuleSocketList);
    ModuleSocketList = nullptr;
    PreparedSocketPhase = ETerInventoryModulePhase::None;
    CompleteModulePhaseSwitch();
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
    if (!bSocketListOpenRequested || !SocketSelectionIndicator || !SocketSelectionIndicator->GetParent()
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
        // --- 인디케이터는 Designer에서 어느 부모에 두어도 그 부모 공간 기준으로 엔트리를 따라간다.
        const FGeometry& ParentGeometry = SocketSelectionIndicator->GetParent()->GetCachedGeometry();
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
        SocketSelectionMoveStart = SocketSelectionIndicator->GetRenderTransform().Translation;
        SocketSelectionMoveElapsed = 0.0f;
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
    if (SocketSelectionMoveCurve)
    {
        SocketSelectionMoveElapsed += DeltaTime;
        const float Progress = SocketSelectionMoveDuration > 0.0f
            ? FMath::Min(SocketSelectionMoveElapsed / SocketSelectionMoveDuration, 1.0f) : 1.0f;
        bSelectionIndicatorMoving = Progress < 1.0f;
        const float Alpha = bSelectionIndicatorMoving ? SocketSelectionMoveCurve->GetFloatValue(Progress) : 1.0f;
        SocketSelectionIndicator->SetRenderTranslation(FMath::Lerp(SocketSelectionMoveStart, SelectionIndicatorTarget, Alpha));
        return;
    }
    const FVector2D Current = SocketSelectionIndicator->GetRenderTransform().Translation;
    const FVector2D Next = FMath::Vector2DInterpTo(Current, SelectionIndicatorTarget,
        DeltaTime, SelectionIndicatorInterpSpeed);
    bSelectionIndicatorMoving = FVector2D::Distance(Next, SelectionIndicatorTarget) > 0.25f;
    SocketSelectionIndicator->SetRenderTranslation(bSelectionIndicatorMoving ? Next : SelectionIndicatorTarget);
}
