#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerInventorySocketWidget.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"

namespace TerInventoryModulePages
{
    int32 Find(ETerInventoryModulePhase Phase);
}

// --- 디자이너에 배치한 Preview/Overview 위젯 수집과 조회 -----------------------------

void UTerInventoryPlayerWidget::GatherModuleWidgets()
{
    ModuleLinks.Reset();
    ModuleTargets.Reset();
    if (!WidgetTree)
    {
        return;
    }
    TArray<UTerInventoryModuleLinkWidget*, TInlineAllocator<16>> Links;
    TSet<FName> OverviewNames;
    WidgetTree->ForEachWidget([&Links, &OverviewNames](UWidget* Widget)
    {
        if (UTerInventoryModuleLinkWidget* Link = Cast<UTerInventoryModuleLinkWidget>(Widget))
        {
            Links.Add(Link);
            if (!Link->OverviewTarget.IsNone())
            {
                OverviewNames.Add(Link->OverviewTarget);
            }
        }
    });
    // --- Overview 위젯은 위치·크기만 제공하는 자리다. 레이아웃은 유지하되 보이지 않고 입력도 받지 않는다.
    const auto HideTarget = [](UWidget* Target)
    {
        if (Target)
        {
            Target->SetRenderOpacity(0.0f);
            Target->SetVisibility(ESlateVisibility::HitTestInvisible);
        }
    };
    Links.StableSort([](const UTerInventoryModuleLinkWidget& A, const UTerInventoryModuleLinkWidget& B)
    {
        return static_cast<uint32>(TerInventoryModulePages::Find(A.Phase))
            < static_cast<uint32>(TerInventoryModulePages::Find(B.Phase));
    });
    for (UTerInventoryModuleLinkWidget* Link : Links)
    {
        if (OverviewNames.Contains(Link->GetFName()))
        {
            HideTarget(Link);
            Link->SetDecorationsVisible(false);
            continue;
        }
        if (Link->Phase == ETerInventoryModulePhase::Burst)
        {
            // --- 버스트 모듈은 대검에 장착되므로 리드라인도 대검을 따라간다.
            Link->WeaponSlot = TerEquipmentSlots::GreatSword;
        }
        FModuleTargets& Targets = ModuleTargets.AddDefaulted_GetRef();
        Targets.Icon = Link->OverviewTarget.IsNone() ? nullptr : GetWidgetFromName(Link->OverviewTarget);
        Targets.List = Link->SocketList.IsNone() ? nullptr
            : Cast<UTerInventoryModuleSocketListWidget>(GetWidgetFromName(Link->SocketList));
        if (UTerInventoryModuleSocketListWidget* List = Targets.List.Get())
        {
            ResetModulePreviewList(List->GetListView());
            Targets.ListTarget = List->OverviewTarget.IsNone() ? nullptr : GetWidgetFromName(List->OverviewTarget);
            if (UTerInventoryModuleSocketListWidget* ListTarget = Cast<UTerInventoryModuleSocketListWidget>(Targets.ListTarget.Get()))
            {
                // --- 투명 자리도 레이아웃 크기를 유지하도록 목록을 접지 않는다.
                ResetModulePreviewList(ListTarget->GetListView());
            }
            HideTarget(Targets.ListTarget.Get());
        }
        ModuleLinks.Add(Link);
    }
    bModulePlacementPending = true;
}

int32 UTerInventoryPlayerWidget::FindModuleListIndex(ETerInventoryModulePhase Phase) const
{
    for (int32 Index = 0; Index < ModuleLinks.Num() && Index < ModuleTargets.Num(); ++Index)
    {
        if (ModuleLinks[Index] && ModuleLinks[Index]->Phase == Phase && ModuleLinks[Index]->ListEntryCount != 0
            && ModuleTargets[Index].List.IsValid())
        {
            return Index;
        }
    }
    return INDEX_NONE;
}

TArray<UTerInventoryModuleLinkWidget*, TInlineAllocator<8>> UTerInventoryPlayerWidget::GetModuleLinks(
    ETerInventoryModulePhase Phase) const
{
    TArray<UTerInventoryModuleLinkWidget*, TInlineAllocator<8>> Links;
    for (UTerInventoryModuleLinkWidget* Link : ModuleLinks)
    {
        if (Link && (Phase == ETerInventoryModulePhase::None || Link->Phase == Phase))
        {
            Links.Add(Link);
        }
    }
    return Links;
}

UTerInventoryModuleLinkWidget* UTerInventoryPlayerWidget::FindWeaponLink(int32 Offset) const
{
    const TArray<UTerInventoryModuleLinkWidget*, TInlineAllocator<8>> Links = GetModuleLinks(ETerInventoryModulePhase::Weapon);
    if (Links.IsEmpty())
    {
        return nullptr;
    }
    const int32 Current = FMath::Max(0, Links.IndexOfByPredicate([this](const UTerInventoryModuleLinkWidget* Link)
    {
        return Link->WeaponSlot == ActiveWeaponSlot;
    }));
    return Links[FMath::Clamp(Current + Offset, 0, Links.Num() - 1)];
}

// --- 하단 안내 버튼과 기존 탐색 동작 연결 -----------------------------

void UTerInventoryPlayerWidget::BindKeyHintButtons()
{
    if (InventoryConfirmHint)
    {
        InventoryConfirmHint->SetClickTarget(InventoryConfirmButton);
        if (!InventoryConfirmButton)
        {
            InventoryConfirmHint->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintConfirm);
        }
    }
    if (InventoryBackHint)
    {
        InventoryBackHint->SetClickTarget(InventoryBackButton);
        if (!InventoryBackButton)
        {
            InventoryBackHint->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintBack);
        }
    }
    if (InventoryConfirmButton)
    {
        InventoryConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintConfirm);
    }
    if (InventoryBackButton)
    {
        InventoryBackButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintBack);
    }
    for (UTerKeyHintWidget* Hint : {InventorySocketDirectionKeyHint.Get(), InventoryItemDirectionKeyHint.Get()})
    {
        if (Hint)
        {
            Hint->OnDirectionClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintDirection);
        }
    }
}

void UTerInventoryPlayerWidget::UnbindKeyHintButtons()
{
    for (UTerKeyHintWidget* HintWidget : {InventoryConfirmHint.Get(), InventoryBackHint.Get()})
    {
        if (HintWidget)
        {
            HintWidget->SetClickTarget(nullptr);
        }
    }
    if (InventoryConfirmHint)
    {
        InventoryConfirmHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintConfirm);
    }
    if (InventoryBackHint)
    {
        InventoryBackHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintBack);
    }
    if (InventoryConfirmButton)
    {
        InventoryConfirmButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintConfirm);
    }
    if (InventoryBackButton)
    {
        InventoryBackButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintBack);
    }
    for (UTerKeyHintWidget* Hint : {InventorySocketDirectionKeyHint.Get(), InventoryItemDirectionKeyHint.Get()})
    {
        if (Hint)
        {
            Hint->OnDirectionClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintDirection);
        }
    }
}

void UTerInventoryPlayerWidget::HandleKeyHintDirection(EUINavigation Direction)
{
    switch (Direction)
    {
    case EUINavigation::Left:
    case EUINavigation::Right:
    {
        const int32 Step = Direction == EUINavigation::Left ? -1 : 1;
        if (!MoveOverviewModuleSelection(Step))
        {
            MoveSocketSelection(Step);
        }
        break;
    }
    case EUINavigation::Up:
    case EUINavigation::Down:
    {
        const int32 Step = Direction == EUINavigation::Up ? -1 : 1;
        if (!MoveOverviewModuleSelection(Step))
        {
            MoveInventorySelection(Step);
        }
        break;
    }
    default:
        break;
    }
}

void UTerInventoryPlayerWidget::HandleKeyHintBack()
{
    if (MenuOwner.IsValid())
    {
        MenuOwner->RequestInventoryBack();
    }
}

void UTerInventoryPlayerWidget::HandleKeyHintConfirm()
{
    if (PendingInventoryListOpacity.IsSet())
    {
        return;
    }
    if (ModuleDockStage == EModuleDockStage::Overview)
    {
        APlayerController* Player = GetOwningPlayer();
        for (UTerInventoryModuleLinkWidget* Link : GetModuleLinks())
        {
            UWidget* Target = Link ? Link->GetNavigationFocusTarget() : nullptr;
            if (Target && Player && Target->HasUserFocus(Player))
            {
                HandleModuleLinkClicked(Link);
                return;
            }
        }
    }
    if (InventoryList)
    {
        InventoryList->SetUserFocus(GetOwningPlayer());
        HandleInventoryItemConfirm(false);
    }
}

// --- 링크 표시와 호버 미리보기 -----------------------------

void UTerInventoryPlayerWidget::BindModuleInputs()
{
    BindKeyHintButtons();
    for (UTerInventoryModuleLinkWidget* Link : GetModuleLinks())
    {
        Link->OnLinkClicked.AddUniqueDynamic(this, &ThisClass::HandleModuleLinkClicked);
        Link->OnLinkHovered.AddUniqueDynamic(this, &ThisClass::HandleModuleLinkHovered);
    }
    if (CharacterPhaseButton)
    {
        CharacterPhaseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectCharacterModules);
    }
    if (WeaponPhaseButton)
    {
        WeaponPhaseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectWeaponModules);
    }
    if (BurstPhaseButton)
    {
        BurstPhaseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectBurstModules);
    }
    if (SugetPhaseButton)
    {
        SugetPhaseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectSugetModules);
    }
    if (SkeletalPhaseButton)
    {
        SkeletalPhaseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectAppearanceSkeletal);
    }
    if (StaticPhaseButton)
    {
        StaticPhaseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectAppearanceStatic);
    }
    for (UButton* Button : {CharacterPhaseButton.Get(), WeaponPhaseButton.Get(),
        BurstPhaseButton.Get(), SugetPhaseButton.Get(), SkeletalPhaseButton.Get(), StaticPhaseButton.Get()})
    {
        if (Button)
        {
            Button->OnHovered.AddUniqueDynamic(this, &ThisClass::RefreshModulePhaseIcons);
            Button->OnUnhovered.AddUniqueDynamic(this, &ThisClass::RefreshModulePhaseIcons);
        }
    }
    for (UTerKeyHintWidget* Hint : {InventoryPreviousModuleHint.Get(), InventoryModuleLeft.Get()})
    {
        if (Hint)
        {
            Hint->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectPreviousModules);
        }
    }
    for (UTerKeyHintWidget* Hint : {InventoryNextModuleHint.Get(), InventoryModuleRight.Get()})
    {
        if (Hint)
        {
            Hint->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectNextModules);
        }
    }
    for (const FModuleTargets& Targets : ModuleTargets)
    {
        if (UListView* List = Targets.List.IsValid() ? Targets.List->GetListView() : nullptr)
        {
            List->OnItemClicked().AddUObject(this, &ThisClass::SelectModuleSocket);
        }
    }
    if (InventoryList)
    {
        InventoryList->OnItemClicked().AddUObject(this, &ThisClass::HandleInventoryItemClicked);
        InventoryList->OnItemSelectionChanged().AddUObject(this, &ThisClass::HandleInventoryBarSelectionChanged);
        InventoryList->OnEntryWidgetReleased().AddUObject(this, &ThisClass::HandleInventoryBarEntryReleased);
        HandleInventoryBarSelectionChanged(InventoryList->GetSelectedItem());
    }
}

void UTerInventoryPlayerWidget::UnbindModuleInputs()
{
    UnbindKeyHintButtons();
    ResetInventorySelectionBar();
    if (InventoryList)
    {
        InventoryList->OnItemClicked().RemoveAll(this);
        InventoryList->OnItemSelectionChanged().RemoveAll(this);
        InventoryList->OnEntryWidgetReleased().RemoveAll(this);
    }
    for (UTerInventoryModuleLinkWidget* Link : GetModuleLinks())
    {
        Link->OnLinkClicked.RemoveDynamic(this, &ThisClass::HandleModuleLinkClicked);
        Link->OnLinkHovered.RemoveDynamic(this, &ThisClass::HandleModuleLinkHovered);
    }
    if (CharacterPhaseButton)
    {
        CharacterPhaseButton->OnClicked.RemoveDynamic(this, &ThisClass::SelectCharacterModules);
    }
    if (WeaponPhaseButton)
    {
        WeaponPhaseButton->OnClicked.RemoveDynamic(this, &ThisClass::SelectWeaponModules);
    }
    if (BurstPhaseButton)
    {
        BurstPhaseButton->OnClicked.RemoveDynamic(this, &ThisClass::SelectBurstModules);
    }
    if (SugetPhaseButton)
    {
        SugetPhaseButton->OnClicked.RemoveDynamic(this, &ThisClass::SelectSugetModules);
    }
    if (SkeletalPhaseButton)
    {
        SkeletalPhaseButton->OnClicked.RemoveDynamic(this, &ThisClass::SelectAppearanceSkeletal);
    }
    if (StaticPhaseButton)
    {
        StaticPhaseButton->OnClicked.RemoveDynamic(this, &ThisClass::SelectAppearanceStatic);
    }
    for (UButton* Button : {CharacterPhaseButton.Get(), WeaponPhaseButton.Get(),
        BurstPhaseButton.Get(), SugetPhaseButton.Get(), SkeletalPhaseButton.Get(), StaticPhaseButton.Get()})
    {
        if (Button)
        {
            Button->OnHovered.RemoveDynamic(this, &ThisClass::RefreshModulePhaseIcons);
            Button->OnUnhovered.RemoveDynamic(this, &ThisClass::RefreshModulePhaseIcons);
        }
    }
    for (UTerKeyHintWidget* Hint : {InventoryPreviousModuleHint.Get(), InventoryModuleLeft.Get()})
    {
        if (Hint)
        {
            Hint->OnClicked.RemoveDynamic(this, &ThisClass::SelectPreviousModules);
        }
    }
    for (UTerKeyHintWidget* Hint : {InventoryNextModuleHint.Get(), InventoryModuleRight.Get()})
    {
        if (Hint)
        {
            Hint->OnClicked.RemoveDynamic(this, &ThisClass::SelectNextModules);
        }
    }
    for (const FModuleTargets& Targets : ModuleTargets)
    {
        if (UListView* List = Targets.List.IsValid() ? Targets.List->GetListView() : nullptr)
        {
            List->OnItemClicked().RemoveAll(this);
        }
    }
}

void UTerInventoryPlayerWidget::SelectCharacterModules()
{
    NavigateModulePhase(ETerInventoryModulePhase::Character);
}

void UTerInventoryPlayerWidget::SelectWeaponModules()
{
    NavigateModulePhase(ETerInventoryModulePhase::Weapon);
    RefreshWeaponSelection();
}

void UTerInventoryPlayerWidget::HandleModuleLinkClicked(UTerInventoryModuleLinkWidget* Link)
{
    if (!IsValid(Link))
    {
        return;
    }
    if (Link->Phase == ETerInventoryModulePhase::Weapon)
    {
        if (CurrentModulePhase == ETerInventoryModulePhase::Weapon && ActiveWeaponSlot != Link->WeaponSlot)
        {
            RequestInventoryItemsEntrance();
        }
        ActiveWeaponSlot = Link->WeaponSlot;
    }
    if (ModuleDockStage == EModuleDockStage::Overview)
    {
        HandleModuleLinkHovered(Link, true);
        SelectModulePhase(Link->Phase);
    }
    else
    {
        NavigateModulePhase(Link->Phase);
    }
    RefreshWeaponSelection();
}

void UTerInventoryPlayerWidget::SelectBurstModules()
{
    NavigateModulePhase(ETerInventoryModulePhase::Burst);
}

void UTerInventoryPlayerWidget::SelectSugetModules()
{
    NavigateModulePhase(ETerInventoryModulePhase::Suget);
}

void UTerInventoryPlayerWidget::SelectAppearanceSkeletal()
{
    NavigateModulePhase(ETerInventoryModulePhase::AppearanceSkeletal);
}

void UTerInventoryPlayerWidget::SelectAppearanceStatic()
{
    NavigateModulePhase(ETerInventoryModulePhase::AppearanceStatic);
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
    for (UTerInventoryModuleLinkWidget* Link : GetModuleLinks())
    {
        Link->ReplayReveal(bBlinkOnly);
    }
}

void UTerInventoryPlayerWidget::ApplyModuleSelection(UTerInventoryModuleLinkWidget* Link,
    bool bSelected)
{
    if (Link)
    {
        Link->SetSelected(bSelected);
    }
}

void UTerInventoryPlayerWidget::RefreshModulePhaseIcons()
{
    struct FPhaseIcon
    {
        ETerInventoryModulePhase Phase;
        const UButton* Button;
        UImage* Icon;
    };
    const FPhaseIcon Icons[] = {
        {ETerInventoryModulePhase::Character, CharacterPhaseButton, CharacterPhaseIcon},
        {ETerInventoryModulePhase::Weapon, WeaponPhaseButton, WeaponPhaseIcon},
        {ETerInventoryModulePhase::Burst, BurstPhaseButton, BurstPhaseIcon},
        {ETerInventoryModulePhase::Suget, SugetPhaseButton, SugetPhaseIcon},
        {ETerInventoryModulePhase::AppearanceSkeletal, SkeletalPhaseButton, SkeletalPhaseIcon},
        {ETerInventoryModulePhase::AppearanceStatic, StaticPhaseButton, StaticPhaseIcon}
    };
    static const FName SelectedParameter(TEXT("Selected"));
    for (const FPhaseIcon& Entry : Icons)
    {
        if (Entry.Icon)
        {
            if (UMaterialInstanceDynamic* Material = Entry.Icon->GetDynamicMaterial())
            {
                const bool bHighlighted = Entry.Phase == CurrentModulePhase
                    || (Entry.Button && Entry.Button->IsHovered());
                Material->SetScalarParameterValue(SelectedParameter, bHighlighted ? 1.0f : 0.0f);
            }
        }
    }
}

void UTerInventoryPlayerWidget::OnModulePhaseChanged_Implementation(ETerInventoryModulePhase Phase)
{
    UpdateInventoryKeyHints(Phase);
    for (UTerInventoryModuleLinkWidget* Link : GetModuleLinks())
    {
        Link->SetNavigationHighlighted(false);
        // --- 무기 그룹은 아이콘마다 장비 슬롯이 다르므로 현재 무기 슬롯만 선택한다.
        ApplyModuleSelection(Link, Link->Phase == Phase
            && (Phase != ETerInventoryModulePhase::Weapon || Link->WeaponSlot == ActiveWeaponSlot));
    }
    RefreshModulePhaseIcons();
    ResetSocketSelection();
    RefreshWeaponSelection();
    if (MenuOwner.IsValid())
    {
        FGameplayTag Profile = OverviewCameraProfile;
        switch (Phase)
        {
        case ETerInventoryModulePhase::Character:
        case ETerInventoryModulePhase::AppearanceSkeletal:
        case ETerInventoryModulePhase::AppearanceStatic:
            Profile = PreviewSocketCameraProfile.IsValid() ? PreviewSocketCameraProfile : EllyCameraProfile;
            break;
        case ETerInventoryModulePhase::Weapon:
        case ETerInventoryModulePhase::Burst:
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
    if (Phase == ETerInventoryModulePhase::None && !GetModuleLinks().IsEmpty())
    {
        RequestNavigationFocus();
    }
}

void UTerInventoryPlayerWidget::UpdateInventoryKeyHints(ETerInventoryModulePhase Phase)
{
    const bool bOverview = Phase == ETerInventoryModulePhase::None;
    if (InventoryItemDirectionKeyHint)
    {
        InventoryItemDirectionKeyHint->SetHint(bOverview ? ETerUIKeyHint::DirectionAll : ETerUIKeyHint::DirectionVertical);
        InventoryItemDirectionKeyHint->SetLabel(bOverview ? NSLOCTEXT("TerInventory", "HintModuleMove", "모듈 선택")
            : NSLOCTEXT("TerInventory", "HintInventoryMove", "인벤토리 이동"));
    }
    if (InventorySocketDirectionKeyHint)
    {
        InventorySocketDirectionKeyHint->SetHint(ETerUIKeyHint::DirectionHorizontal);
        InventorySocketDirectionKeyHint->SetVisibility(bOverview ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    }
    if (InventoryConfirmHint)
    {
        InventoryConfirmHint->SetLabel(bOverview ? NSLOCTEXT("TerInventory", "HintSelect", "선택")
            : NSLOCTEXT("TerInventory", "HintEquip", "장착"));
    }
    if (!bOverview)
    {
        RefreshConfirmHintLabel();
    }
    if (InventoryBackHint)
    {
        InventoryBackHint->SetLabel(bOverview ? NSLOCTEXT("TerInventory", "HintClose", "닫기")
            : NSLOCTEXT("TerInventory", "HintBack", "뒤로가기"));
    }
}

void UTerInventoryPlayerWidget::ApplyModuleFrame(int32 Index)
{
    UTerInventoryModuleLinkWidget* Link = ModuleLinks[Index];
    if (!Link)
    {
        return;
    }
    const FModuleTargets& Targets = ModuleTargets[Index];
    const FTerInventoryModuleDockFrame Frame = GetModuleLinkDockFrame(Link->Phase);
    // --- Preview 아이콘과 목록은 연동된 Overview 위젯의 위치·크기로 같은 진행도만큼 보간한다.
    bool bPlaced = TerInventoryModulePlacement::PlaceToTarget(*Link, Targets.Icon.Get(), Frame.Progress);
    if (UTerInventoryModuleSocketListWidget* List = Targets.List.Get())
    {
        bPlaced &= TerInventoryModulePlacement::PlaceToTarget(*List, Targets.ListTarget.Get(), Frame.Progress);
    }
    if (!bPlaced)
    {
        bModulePlacementPending = true;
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

void UTerInventoryPlayerWidget::UpdateModuleLinkFrames(bool bOnlyDocked)
{
    const int32 Count = FMath::Min(ModuleLinks.Num(), ModuleTargets.Num());
    for (int32 Index = 0; Index < Count; ++Index)
    {
        if (ModuleLinks[Index] && (!bOnlyDocked || ModuleLinks[Index]->Phase == DockPhase))
        {
            ApplyModuleFrame(Index);
        }
    }
}

void UTerInventoryPlayerWidget::OnModuleDockUpdated_Implementation()
{
    if (ModuleDockStage == EModuleDockStage::Blinking || ModuleDockStage == EModuleDockStage::Moving
        || ModuleDockStage == EModuleDockStage::SwitchEntering)
    {
        PrepareModuleSocketLayout();
    }
    UpdateModuleLinkFrames(false);
    RefreshModuleSocketList();
    // --- View Binding 수신과 정보 연출을 분리하여 해칭 전환 완료 뒤에만 재생한다.
    const bool bInformationReady = ModuleDockStage == EModuleDockStage::Focused;
    if (EquippedModuleInfo)
    {
        EquippedModuleInfo->SetPresentationEnabled(bInformationReady);
    }
    if (SelectedModuleInfo)
    {
        SelectedModuleInfo->SetPresentationEnabled(bInformationReady
            || ModuleDockStage == EModuleDockStage::Overview);
    }
}

UListView* UTerInventoryPlayerWidget::FindModulePreviewList(ETerInventoryModulePhase Phase) const
{
    const int32 Index = FindModuleListIndex(Phase);
    return Index != INDEX_NONE ? ModuleTargets[Index].List->GetListView() : nullptr;
}

void UTerInventoryPlayerWidget::HandleModuleLinkHovered(UTerInventoryModuleLinkWidget* Link, bool bHovered)
{
    if (IsValid(Link) && bHovered)
    {
        ClearInventorySelection();
    }
    if (ModuleDockStage != EModuleDockStage::Overview || !IsValid(Link))
    {
        return;
    }
    if (bHovered)
    {
        if (HoveredModulePhase != Link->Phase)
        {
            BeginModuleHoverClose();
            UListView* List = FindModulePreviewList(Link->Phase);
            if (!List)
            {
                return;
            }
            CancelClosingModulePreview(List);
            HoveredModulePhase = Link->Phase;
            List->SetListItems(BuildModuleSocketItems(HoveredModulePhase));
            List->SetRenderOpacity(1.0f);
            List->SetVisibility(ESlateVisibility::Visible);
        }
        HoveredModuleLink = Link;
        HoverCloseRemaining = -1.0f;
    }
    else if (HoveredModuleLink.Get() == Link)
    {
        HoverCloseRemaining = ModuleHoverLeaveDelay;
    }
}

void UTerInventoryPlayerWidget::UpdateModuleHover(float DeltaTime)
{
    UpdateClosingModulePreviews(DeltaTime);
    if (ModuleDockStage != EModuleDockStage::Overview || HoverCloseRemaining < 0.0f)
    {
        return;
    }
    const UListView* List = FindModulePreviewList(HoveredModulePhase);
    const UTerInventoryModuleLinkWidget* Link = HoveredModuleLink.Get();
    const FVector2D CursorPosition = FSlateApplication::Get().GetCursorPos();
    if ((Link && Link->IsHovered()) || (List && List->IsVisible()
        && (List->IsHovered() || List->GetCachedGeometry().IsUnderLocation(CursorPosition))))
    {
        HoverCloseRemaining = ModuleHoverLeaveDelay;
        return;
    }
    HoverCloseRemaining -= FMath::Max(0.0f, DeltaTime);
    if (HoverCloseRemaining <= 0.0f)
    {
        BeginModuleHoverClose();
    }
}

void UTerInventoryPlayerWidget::BeginModuleHoverClose()
{
    if (HoveredModulePhase == ETerInventoryModulePhase::None)
    {
        return;
    }
    UListView* List = FindModulePreviewList(HoveredModulePhase);
    const TWeakObjectPtr<UTerInventoryModuleLinkWidget> Link = HoveredModuleLink;
    HoveredModulePhase = ETerInventoryModulePhase::None;
    HoveredModuleLink.Reset();
    HoverCloseRemaining = -1.0f;
    if (List)
    {
        const float Duration = PlaySocketEntriesClose(List);
        if (Duration > 0.0f)
        {
            FClosingModulePreview& Closing = ClosingModulePreviews.AddDefaulted_GetRef();
            Closing.List = List;
            Closing.Link = Link;
            Closing.Remaining = Duration;
            List->SetVisibility(ESlateVisibility::HitTestInvisible);
        }
        else
        {
            ResetModulePreviewList(List);
        }
    }
    if (ModuleDockStage == EModuleDockStage::Overview)
    {
        ModuleSocketItems.Reset();
    }
}

void UTerInventoryPlayerWidget::UpdateClosingModulePreviews(float DeltaTime)
{
    for (int32 Index = ClosingModulePreviews.Num() - 1; Index >= 0; --Index)
    {
        FClosingModulePreview& Closing = ClosingModulePreviews[Index];
        UListView* List = Closing.List.Get();
        UTerInventoryModuleLinkWidget* Link = Closing.Link.Get();
        if (List && Link && ModuleDockStage == EModuleDockStage::Overview
            && (Link->IsHovered() || List->GetCachedGeometry().IsUnderLocation(FSlateApplication::Get().GetCursorPos())))
        {
            // --- 종료 중 재진입하면 이전 종료 예약을 취소하고 해당 행을 다시 연다.
            HandleModuleLinkHovered(Link, true);
            if (!Link->IsHovered())
            {
                HoverCloseRemaining = ModuleHoverLeaveDelay;
            }
            return;
        }
        Closing.Remaining -= FMath::Max(0.0f, DeltaTime);
        if (!List || Closing.Remaining <= 0.0f)
        {
            ResetModulePreviewList(List);
            ClosingModulePreviews.RemoveAt(Index, 1, EAllowShrinking::No);
        }
    }
}

void UTerInventoryPlayerWidget::CancelClosingModulePreview(UListView* List)
{
    for (int32 Index = ClosingModulePreviews.Num() - 1; Index >= 0; --Index)
    {
        if (ClosingModulePreviews[Index].List.Get() == List)
        {
            ResetModulePreviewList(List);
            ClosingModulePreviews.RemoveAt(Index, 1, EAllowShrinking::No);
        }
    }
}

void UTerInventoryPlayerWidget::ResetModulePreviewList(UListView* List)
{
    if (!List)
    {
        return;
    }
    // --- 접지 않고 투명하게 둔다. 레이아웃이 유지되어야 다음 표시 전에 Overview 배치를 계산할 수 있다.
    List->SetVisibility(ESlateVisibility::HitTestInvisible);
    List->SetRenderOpacity(0.0f);
    for (UUserWidget* Widget : List->GetDisplayedEntryWidgets())
    {
        if (UTerInventoryModuleSocketEntryWidget* Entry = Cast<UTerInventoryModuleSocketEntryWidget>(Widget))
        {
            Entry->CancelSocketPresentation();
        }
    }
    List->ClearListItems();
}

void UTerInventoryPlayerWidget::ClearModuleHover()
{
    for (const FClosingModulePreview& Closing : ClosingModulePreviews)
    {
        ResetModulePreviewList(Closing.List.Get());
    }
    ClosingModulePreviews.Reset();
    if (HoveredModulePhase == ETerInventoryModulePhase::None)
    {
        return;
    }
    ResetModulePreviewList(FindModulePreviewList(HoveredModulePhase));
    HoveredModulePhase = ETerInventoryModulePhase::None;
    HoveredModuleLink.Reset();
    HoverCloseRemaining = -1.0f;
    if (ModuleDockStage == EModuleDockStage::Overview)
    {
        ModuleSocketItems.Reset();
    }
}
