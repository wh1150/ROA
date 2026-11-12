#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "Components/TextBlock.h"
#include "CommonInputSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Components/WidgetSwitcher.h"
#include "Framework/Application/SlateApplication.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerInventorySocketWidget.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"

// --- 하단 안내 버튼과 기존 탐색 동작 연결 -----------------------------

void UTerInventoryPlayerWidget::BindKeyHintButtons()
{
    if (InventoryConfirmHint)
    {
        InventoryConfirmHint->SetClickTarget(InventoryConfirmButton);
    }
    if (InventoryBackHint)
    {
        InventoryBackHint->SetClickTarget(InventoryBackButton);
    }
    if (InventoryPreviousModuleHint)
    {
        InventoryPreviousModuleHint->SetClickTarget(Button_105);
    }
    if (InventoryNextModuleHint)
    {
        InventoryNextModuleHint->SetClickTarget(Button_1);
    }
    if (InventoryConfirmButton)
    {
        InventoryConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintConfirm);
    }
    if (InventoryBackButton)
    {
        InventoryBackButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintBack);
    }
    if (InventorySocketPreviousButton)
    {
        InventorySocketPreviousButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintLeft);
    }
    if (InventorySocketNextButton)
    {
        InventorySocketNextButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintRight);
    }
    if (InventoryMoveUpButton)
    {
        InventoryMoveUpButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintUp);
    }
    if (InventoryMoveDownButton)
    {
        InventoryMoveDownButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintDown);
    }
    if (InventoryMoveLeftButton)
    {
        InventoryMoveLeftButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintLeft);
    }
    if (InventoryMoveRightButton)
    {
        InventoryMoveRightButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintRight);
    }
}

void UTerInventoryPlayerWidget::UnbindKeyHintButtons()
{
    for (UTerKeyHintWidget* HintWidget : {InventoryConfirmHint.Get(), InventoryBackHint.Get(),
        InventoryPreviousModuleHint.Get(), InventoryNextModuleHint.Get()})
    {
        if (HintWidget)
        {
            HintWidget->SetClickTarget(nullptr);
        }
    }
    if (InventoryConfirmButton)
    {
        InventoryConfirmButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintConfirm);
    }
    if (InventoryBackButton)
    {
        InventoryBackButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintBack);
    }
    if (InventorySocketPreviousButton)
    {
        InventorySocketPreviousButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintLeft);
    }
    if (InventorySocketNextButton)
    {
        InventorySocketNextButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintRight);
    }
    if (InventoryMoveUpButton)
    {
        InventoryMoveUpButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintUp);
    }
    if (InventoryMoveDownButton)
    {
        InventoryMoveDownButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintDown);
    }
    if (InventoryMoveLeftButton)
    {
        InventoryMoveLeftButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintLeft);
    }
    if (InventoryMoveRightButton)
    {
        InventoryMoveRightButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintRight);
    }
}

void UTerInventoryPlayerWidget::HandleKeyHintLeft()
{
    if (!MoveOverviewModuleSelection(-1))
    {
        MoveSocketSelection(-1);
    }
}

void UTerInventoryPlayerWidget::HandleKeyHintRight()
{
    if (!MoveOverviewModuleSelection(1))
    {
        MoveSocketSelection(1);
    }
}

void UTerInventoryPlayerWidget::HandleKeyHintUp()
{
    if (!MoveOverviewModuleSelection(-1))
    {
        MoveInventorySelection(-1);
    }
}

void UTerInventoryPlayerWidget::HandleKeyHintDown()
{
    if (!MoveOverviewModuleSelection(1))
    {
        MoveInventorySelection(1);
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
        for (UTerInventoryModuleLinkWidget* Link : {CharacterModuleLink.Get(), WeaponModuleLink.Get(),
            GreatSwordModuleLink.Get(), BurstModuleLink.Get(), SugetModuleLink.Get()})
        {
            UWidget* Target = Link ? Link->GetNavigationFocusTarget() : nullptr;
            if (Target && Player && Target->HasUserFocus(Player))
            {
                HandleModuleLinkClicked(Link);
                return;
            }
        }
    }
    if (CommonListView_88)
    {
        CommonListView_88->SetUserFocus(GetOwningPlayer());
        HandleInventoryItemConfirm(false);
    }
}

// --- 링크 표시와 호버 미리보기 -----------------------------

void UTerInventoryPlayerWidget::BindModuleInputs()
{
    BindKeyHintButtons();
    if (BurstModuleLink)
    {
        BurstModuleLink->Phase = ETerInventoryModulePhase::Burst;
        BurstModuleLink->WeaponSlot = TerEquipmentSlots::GreatSword;
    }
    if (GreatSwordModuleLink)
    {
        GreatSwordModuleLink->WeaponSlot = TerEquipmentSlots::GreatSword;
    }
    for (UTerInventoryModuleLinkWidget* Link : {CharacterModuleLink.Get(), WeaponModuleLink.Get(),
        GreatSwordModuleLink.Get(), BurstModuleLink.Get(), SugetModuleLink.Get()})
    {
        if (Link)
        {
            Link->OnLinkClicked.AddUniqueDynamic(this, &ThisClass::HandleModuleLinkClicked);
            Link->OnLinkHovered.AddUniqueDynamic(this, &ThisClass::HandleModuleLinkHovered);
        }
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
    for (UButton* Button : {CharacterPhaseButton.Get(), WeaponPhaseButton.Get(),
        BurstPhaseButton.Get(), SugetPhaseButton.Get()})
    {
        if (Button)
        {
            Button->OnHovered.AddUniqueDynamic(this, &ThisClass::RefreshModulePhaseIcons);
            Button->OnUnhovered.AddUniqueDynamic(this, &ThisClass::RefreshModulePhaseIcons);
        }
    }
    if (Button_105)
    {
        Button_105->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectPreviousModules);
    }
    if (Button_1)
    {
        Button_1->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectNextModules);
    }
    for (UListView* List : {ModuleSocketList.Get(), CharacterModulePreviewList.Get(),
        BurstModuleSocketList.Get(), SugetModulePreviewList.Get()})
    {
        if (List)
        {
            List->OnItemClicked().AddUObject(this, &ThisClass::SelectModuleSocket);
        }
    }
    if (CommonListView_88)
    {
        CommonListView_88->OnItemClicked().AddUObject(this, &ThisClass::HandleInventoryItemClicked);
    }
}

void UTerInventoryPlayerWidget::UnbindModuleInputs()
{
    UnbindKeyHintButtons();
    if (CommonListView_88)
    {
        CommonListView_88->OnItemClicked().RemoveAll(this);
    }
    for (UTerInventoryModuleLinkWidget* Link : {CharacterModuleLink.Get(), WeaponModuleLink.Get(),
        GreatSwordModuleLink.Get(), BurstModuleLink.Get(), SugetModuleLink.Get()})
    {
        if (Link)
        {
            Link->OnLinkClicked.RemoveDynamic(this, &ThisClass::HandleModuleLinkClicked);
            Link->OnLinkHovered.RemoveDynamic(this, &ThisClass::HandleModuleLinkHovered);
        }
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
    for (UButton* Button : {CharacterPhaseButton.Get(), WeaponPhaseButton.Get(),
        BurstPhaseButton.Get(), SugetPhaseButton.Get()})
    {
        if (Button)
        {
            Button->OnHovered.RemoveDynamic(this, &ThisClass::RefreshModulePhaseIcons);
            Button->OnUnhovered.RemoveDynamic(this, &ThisClass::RefreshModulePhaseIcons);
        }
    }
    if (Button_105)
    {
        Button_105->OnClicked.RemoveDynamic(this, &ThisClass::SelectPreviousModules);
    }
    if (Button_1)
    {
        Button_1->OnClicked.RemoveDynamic(this, &ThisClass::SelectNextModules);
    }
    for (UListView* List : {ModuleSocketList.Get(), CharacterModulePreviewList.Get(),
        BurstModuleSocketList.Get(), SugetModulePreviewList.Get()})
    {
        if (List)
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
        GreatSwordModuleLink.Get(), BurstModuleLink.Get(), SugetModuleLink.Get()})
    {
        if (Link)
        {
            Link->ReplayReveal(bBlinkOnly);
        }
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
        {ETerInventoryModulePhase::Suget, SugetPhaseButton, SugetPhaseIcon}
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
    for (UTerInventoryModuleLinkWidget* Link : {CharacterModuleLink.Get(), WeaponModuleLink.Get(),
        GreatSwordModuleLink.Get(), BurstModuleLink.Get(), SugetModuleLink.Get()})
    {
        if (Link)
        {
            Link->SetNavigationHighlighted(false);
        }
    }
    UpdateInventoryKeyHints(Phase);
    ApplyModuleSelection(CharacterModuleLink, Phase == ETerInventoryModulePhase::Character);
    ApplyModuleSelection(WeaponModuleLink,
        Phase == ETerInventoryModulePhase::Weapon && ActiveWeaponSlot == TerEquipmentSlots::Katana);
    ApplyModuleSelection(GreatSwordModuleLink,
        Phase == ETerInventoryModulePhase::Weapon && ActiveWeaponSlot == TerEquipmentSlots::GreatSword);
    ApplyModuleSelection(BurstModuleLink, Phase == ETerInventoryModulePhase::Burst);
    ApplyModuleSelection(SugetModuleLink, Phase == ETerInventoryModulePhase::Suget);
    RefreshModulePhaseIcons();
    ResetSocketSelection();
    RefreshWeaponSelection();
    if (MenuOwner.IsValid())
    {
        FGameplayTag Profile = OverviewCameraProfile;
        switch (Phase)
        {
        case ETerInventoryModulePhase::Character:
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
    if (Phase == ETerInventoryModulePhase::None && CharacterModuleLink)
    {
        RequestNavigationFocus();
    }
}

void UTerInventoryPlayerWidget::UpdateInventoryKeyHints(ETerInventoryModulePhase Phase)
{
    const bool bOverview = Phase == ETerInventoryModulePhase::None;
    if (InventoryItemMoveHintLabel)
    {
        InventoryItemMoveHintLabel->SetText(bOverview ? NSLOCTEXT("TerInventory", "HintModuleMove", "모듈 선택")
            : NSLOCTEXT("TerInventory", "HintInventoryMove", "인벤토리 이동"));
    }
    const UCommonInputSubsystem* Input = GetOwningLocalPlayer() ? UCommonInputSubsystem::Get(GetOwningLocalPlayer()) : nullptr;
    UpdateInventoryDirectionGlyphs(Input ? Input->GetCurrentInputType() : ECommonInputType::MouseAndKeyboard);
    if (InventorySocketMoveHint)
    {
        InventorySocketMoveHint->SetVisibility(bOverview ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    }
    for (UButton* Button : {InventoryMoveLeftButton.Get(), InventoryMoveRightButton.Get()})
    {
        if (Button)
        {
            Button->SetVisibility(bOverview ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        }
    }
    if (InventoryConfirmHint)
    {
        InventoryConfirmHint->SetLabel(bOverview ? NSLOCTEXT("TerInventory", "HintSelect", "선택")
            : NSLOCTEXT("TerInventory", "HintEquip", "장착"));
    }
    if (InventoryBackHint)
    {
        InventoryBackHint->SetLabel(bOverview ? NSLOCTEXT("TerInventory", "HintClose", "닫기")
            : NSLOCTEXT("TerInventory", "HintBack", "뒤로가기"));
    }
}

void UTerInventoryPlayerWidget::UpdateInventoryDirectionGlyphs(ECommonInputType InputType)
{
    // --- 디자이너 Switcher의 첫 슬롯은 키보드, 두 번째 슬롯은 패드다.
    const int32 Index = InputType == ECommonInputType::Gamepad ? 1 : 0;
    if (InventorySocketMoveGlyph)
    {
        InventorySocketMoveGlyph->SetActiveWidgetIndex(Index);
    }
    if (InventoryItemMoveGlyph)
    {
        InventoryItemMoveGlyph->SetActiveWidgetIndex(CurrentModulePhase == ETerInventoryModulePhase::None ? Index + 2 : Index);
    }
}

void UTerInventoryPlayerWidget::ApplyModuleLinkFrame(UTerInventoryModuleLinkWidget* Link,
    ETerInventoryModulePhase Phase)
{
    if (!Link)
    {
        return;
    }
    FTerInventoryModuleDockFrame Frame = GetModuleLinkDockFrame(Phase);
    UWidget* Destination = ModuleLinkDockAnchor ? ModuleLinkDockAnchor.Get() : ModuleSocketOverlay.Get();
    if (Link == GreatSwordModuleLink.Get() && WeaponModuleLink && Destination && Frame.Progress > 0.0f)
    {
        const FGeometry& LinkGeometry = WeaponModuleLink->GetCachedGeometry();
        const FGeometry& DockGeometry = Destination->GetCachedGeometry();
        const auto LinkToDock = Concatenate(LinkGeometry.GetAccumulatedLayoutTransform(),
            Inverse(DockGeometry.GetAccumulatedLayoutTransform()));
        const float LinkWidth = TransformVector(LinkToDock, FVector2f(LinkGeometry.GetLocalSize())).X;
        Frame.DestinationOffset.X = LinkWidth * Frame.ScaleMultiplier + WeaponDockLinkGap;
    }
    const FWidgetTransform Transform = Link->GetDockRenderTransform(Destination, Frame);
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

void UTerInventoryPlayerWidget::UpdateModuleLinkFrames(bool bOnlyDocked)
{
    for (UTerInventoryModuleLinkWidget* Link : {CharacterModuleLink.Get(), WeaponModuleLink.Get(),
        GreatSwordModuleLink.Get(), BurstModuleLink.Get(), SugetModuleLink.Get()})
    {
        if (Link && (!bOnlyDocked || Link->Phase == DockPhase))
        {
            ApplyModuleLinkFrame(Link, Link->Phase);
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
    UpdateModulePreviewDock();
    RefreshModuleSocketList();
    // --- View Binding 수신과 정보 연출을 분리하여 해칭 전환 완료 뒤에만 재생한다.
    const bool bInformationReady = ModuleDockStage == EModuleDockStage::Focused;
    if (EquipedSocketInfo)
    {
        EquipedSocketInfo->SetPresentationEnabled(bInformationReady);
    }
    if (SelectedSocketInfo)
    {
        SelectedSocketInfo->SetPresentationEnabled(bInformationReady
            || ModuleDockStage == EModuleDockStage::Overview);
    }
}

void UTerInventoryPlayerWidget::UpdateModulePreviewDock()
{
    UListView* List = FindModulePreviewList(HoveredModulePhase);
    if (!List || !ModuleSocketList || !List->GetParent() || HoveredModulePhase != DockPhase
        || (ModuleDockStage != EModuleDockStage::Blinking && ModuleDockStage != EModuleDockStage::Moving))
    {
        return;
    }
    // --- 열린 목록은 크기를 유지하고 기존 위치에서 도킹 목록 위치까지 함께 이동한다.
    const FGeometry& ParentGeometry = List->GetParent()->GetCachedGeometry();
    const FGeometry& ListGeometry = List->GetCachedGeometry();
    const FGeometry& DestinationGeometry = ModuleSocketList->GetCachedGeometry();
    if (DestinationGeometry.GetLocalSize().IsNearlyZero())
    {
        return;
    }
    const FVector2D Origin = ParentGeometry.AbsoluteToLocal(FVector2D(TransformPoint(
        ListGeometry.GetAccumulatedLayoutTransform(), FVector2f::ZeroVector)));
    const FVector2D Goal = ParentGeometry.AbsoluteToLocal(FVector2D(TransformPoint(
        DestinationGeometry.GetAccumulatedLayoutTransform(), FVector2f::ZeroVector)));
    FWidgetTransform Transform = HoverListHomeTransform;
    Transform.Translation = FMath::Lerp(HoverListHomeTransform.Translation, Goal - Origin, DockProgress);
    if (List->GetRenderTransform() != Transform)
    {
        List->SetRenderTransform(Transform);
    }
}

UListView* UTerInventoryPlayerWidget::FindModulePreviewList(ETerInventoryModulePhase Phase) const
{
    switch (Phase)
    {
    case ETerInventoryModulePhase::Character: return CharacterModulePreviewList.Get();
    case ETerInventoryModulePhase::Burst: return BurstModuleSocketList.Get();
    case ETerInventoryModulePhase::Suget: return SugetModulePreviewList.Get();
    default: return nullptr;
    }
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
            HoverListHomeTransform = List->GetRenderTransform();
            List->SetListItems(BuildModuleSocketItems(HoveredModulePhase));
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
            Closing.HomeTransform = HoverListHomeTransform;
            Closing.Remaining = Duration;
            List->SetVisibility(ESlateVisibility::HitTestInvisible);
        }
        else
        {
            ResetModulePreviewList(List, HoverListHomeTransform);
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
            ResetModulePreviewList(List, Closing.HomeTransform);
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
            ResetModulePreviewList(List, ClosingModulePreviews[Index].HomeTransform);
            ClosingModulePreviews.RemoveAt(Index, 1, EAllowShrinking::No);
        }
    }
}

void UTerInventoryPlayerWidget::ResetModulePreviewList(UListView* List, const FWidgetTransform& HomeTransform)
{
    if (!List)
    {
        return;
    }
    List->SetVisibility(ESlateVisibility::Collapsed);
    List->SetRenderTransform(HomeTransform);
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
        ResetModulePreviewList(Closing.List.Get(), Closing.HomeTransform);
    }
    ClosingModulePreviews.Reset();
    if (HoveredModulePhase == ETerInventoryModulePhase::None)
    {
        return;
    }
    ResetModulePreviewList(FindModulePreviewList(HoveredModulePhase), HoverListHomeTransform);
    HoveredModulePhase = ETerInventoryModulePhase::None;
    HoveredModuleLink.Reset();
    HoverCloseRemaining = -1.0f;
    if (ModuleDockStage == EModuleDockStage::Overview)
    {
        ModuleSocketItems.Reset();
    }
}
