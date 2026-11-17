#include "UI/Skill/TerSkillScreenWidget.h"

#include "Algo/Find.h"
#include "Animation/WidgetAnimation.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Currency/TerCurrencyComponent.h"
#include "GameFramework/PlayerState.h"
#include "Skill/TerSkillComponent.h"
#include "TerLogChannels.h"
#include "UI/Skill/TerSkillDetailWidget.h"
#include "UI/Skill/TerSkillNodeWidget.h"
#include "UI/Skill/TerSkillTreeWidget.h"

UTerSkillScreenWidget::UTerSkillScreenWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    InputConfig = ETerUIWidgetInputMode::Menu;
    bIsBackHandler = true;
}

void UTerSkillScreenWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    if (Background)
    {
        Background->SetColorAndOpacity(BackgroundColor);
        // --- 빈 곳 클릭을 화면이 받도록 한다. 통과시키면 아래 게임 뷰포트가 클릭과 포커스를 가져간다.
        Background->SetVisibility(ESlateVisibility::Visible);
    }
    if (DetailBox)
    {
        DetailBox->SetWidthOverride(DetailPanelWidth);
    }
}

bool UTerSkillScreenWidget::NativeOnHandleBackAction()
{
    HandleBack();
    return true;
}

void UTerSkillScreenWidget::NativeOnActivated()
{
    Super::NativeOnActivated();
    // --- 다시 열 때 닫기·설명창 상태를 초기화하고 여는 애니메이션을 재생한다.
    bClosing = false;
    bDetailShown = false;
    if (DetailBox)
    {
        DetailBox->SetVisibility(ESlateVisibility::Collapsed);
    }
    // --- 화면이 재사용되거나 닫혀 있는 동안 스킬이 바뀌었을 수 있으므로 다시 읽는다.
    RefreshFromSkills();
    TerSkillUI::PlaySound(this, OpenSound);
    if (OpenAnim)
    {
        PlayAnimation(OpenAnim);
    }
    // --- 열 때는 항상 트리 전체 보기로 시작한다.
    if (SkillTree)
    {
        SkillTree->PlayOpenIntro();
    }
}

void UTerSkillScreenWidget::HandleBack()
{
    if (bClosing)
    {
        return;
    }
    // --- Focus에서는 전체 보기로 돌아가고, 전체 보기에서는 화면을 닫는다.
    if (SkillTree && SkillTree->GetViewMode() == ETerSkillTreeViewMode::Focus)
    {
        if (SkillDetail)
        {
            SkillDetail->EndHold();
        }
        SkillTree->SetViewMode(ETerSkillTreeViewMode::Idle);
        return;
    }
    CloseScreen();
}

void UTerSkillScreenWidget::CloseScreen()
{
    if (bClosing)
    {
        return;
    }
    if (SkillDetail)
    {
        SkillDetail->EndHold();
    }
    TerSkillUI::PlaySound(this, CloseSound);
    if (!CloseAnim)
    {
        DeactivateWidget();
        return;
    }
    // --- 닫기 애니메이션이 끝난 뒤에 닫는다(HandleCloseAnimFinished).
    bClosing = true;
    OnCloseStarted();
    PlayAnimation(CloseAnim);
}

void UTerSkillScreenWidget::HandleCloseAnimFinished()
{
    if (bClosing)
    {
        bClosing = false;
        DeactivateWidget();
    }
}

void UTerSkillScreenWidget::SetDetailShown(const bool bShown)
{
    if (!DetailBox || bDetailShown == bShown)
    {
        return;
    }
    bDetailShown = bShown;
    if (bShown)
    {
        if (DetailHideAnim)
        {
            StopAnimation(DetailHideAnim);
        }
        DetailBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        if (DetailShowAnim)
        {
            PlayAnimation(DetailShowAnim);
        }
    }
    else if (DetailHideAnim)
    {
        // --- 숨김 애니메이션이 끝나면 HandleDetailHideAnimFinished에서 접는다.
        if (DetailShowAnim)
        {
            StopAnimation(DetailShowAnim);
        }
        PlayAnimation(DetailHideAnim);
    }
    else
    {
        DetailBox->SetVisibility(ESlateVisibility::Collapsed);
    }
    OnDetailVisibilityChanged(bShown);
}

void UTerSkillScreenWidget::HandleDetailHideAnimFinished()
{
    // --- 숨기는 도중 다시 나타나기로 바뀌었으면 접지 않는다.
    if (!bDetailShown && DetailBox)
    {
        DetailBox->SetVisibility(ESlateVisibility::Collapsed);
    }
}

FReply UTerSkillScreenWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    // --- 닫기 애니메이션 중에는 모든 키 입력을 막는다.
    if (bClosing)
    {
        return FReply::Handled();
    }
    // --- 인벤토리와 같이 Menu 입력에서는 화면이 닫기 키를 직접 처리해 일시정지 메뉴가 같이 열리지 않게 한다.
    const FKey Key = Event.GetKey();
    if (!Event.IsRepeat() && (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right))
    {
        HandleBack();
        return FReply::Handled();
    }
    // --- 전체 보기에서 방향 입력은 노드를 옮기지 않고 현재 노드로 확대만 한다.
    static const FKey DirectionKeys[] = {
        EKeys::Up, EKeys::Down, EKeys::Left, EKeys::Right,
        EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right,
        EKeys::Gamepad_LeftStick_Up, EKeys::Gamepad_LeftStick_Down, EKeys::Gamepad_LeftStick_Left, EKeys::Gamepad_LeftStick_Right};
    if (SkillTree && SkillTree->GetViewMode() == ETerSkillTreeViewMode::Idle && SkillTree->GetSelectedNode()
        && Algo::Find(DirectionKeys, Key))
    {
        SkillTree->SetViewMode(ETerSkillTreeViewMode::Focus);
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void UTerSkillScreenWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (CloseButton)
    {
        CloseButton->OnClicked.AddDynamic(this, &ThisClass::CloseScreen);
    }
    if (CloseAnim)
    {
        FWidgetAnimationDynamicEvent CloseFinished;
        CloseFinished.BindDynamic(this, &ThisClass::HandleCloseAnimFinished);
        BindToAnimationFinished(CloseAnim, CloseFinished);
    }
    if (DetailHideAnim)
    {
        FWidgetAnimationDynamicEvent HideFinished;
        HideFinished.BindDynamic(this, &ThisClass::HandleDetailHideAnimFinished);
        BindToAnimationFinished(DetailHideAnim, HideFinished);
    }
    if (SkillTree)
    {
        SkillTree->OnSkillNodeSelected.AddDynamic(this, &ThisClass::HandleNodeSelected);
        SkillTree->OnSkillNodePressed.AddDynamic(this, &ThisClass::HandleNodePressed);
        SkillTree->OnSkillNodeReleased.AddDynamic(this, &ThisClass::HandleNodeReleased);
        SkillTree->OnLineReachedNode.AddDynamic(this, &ThisClass::HandleLineReachedNode);
    }
    if (SkillDetail)
    {
        SkillDetail->OnLearnRequested.AddDynamic(this, &ThisClass::HandleLearnRequested);
        // --- 트리는 Pre Construct에서 이미 첫 노드를 골랐을 수 있다.
        SkillDetail->SetSkill(SkillTree ? SkillTree->GetSelectedNode() : nullptr);
    }
}

void UTerSkillScreenWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this))
    {
        Currency->OnNuxChanged.AddUniqueDynamic(this, &ThisClass::HandleNuxChanged);
    }
    if (UTerSkillComponent* Skills = GetOwningPlayerState() ? GetOwningPlayerState()->FindComponentByClass<UTerSkillComponent>() : nullptr)
    {
        Skills->OnSkillsChanged.Remove(SkillsChangedHandle);
        SkillsChangedHandle = Skills->OnSkillsChanged.AddUObject(this, &ThisClass::HandleSkillsChanged);
    }
    RefreshNuxText();
}

void UTerSkillScreenWidget::NativeDestruct()
{
    if (UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this))
    {
        Currency->OnNuxChanged.RemoveDynamic(this, &ThisClass::HandleNuxChanged);
    }
    if (UTerSkillComponent* Skills = GetOwningPlayerState() ? GetOwningPlayerState()->FindComponentByClass<UTerSkillComponent>() : nullptr)
    {
        Skills->OnSkillsChanged.Remove(SkillsChangedHandle);
    }
    SkillsChangedHandle.Reset();
    Super::NativeDestruct();
}

void UTerSkillScreenWidget::HandleNuxChanged(int32 OldNux, int32 NewNux)
{
    RefreshNuxText();
}

void UTerSkillScreenWidget::RefreshNuxText()
{
    if (!NuxText)
    {
        return;
    }
    const UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this);
    NuxText->SetText(FText::Format(NuxFormat, FText::AsNumber(Currency ? Currency->GetNux() : 0)));
}

FReply UTerSkillScreenWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    // --- 노드·버튼이 처리하지 않은 클릭(빈 곳)은 여기서 소비하고 포커스를 선택 노드에 둔다.
    const UWidget* Target = SkillTree ? SkillTree->GetNavigationFocusTarget() : nullptr;
    const TSharedPtr<SWidget> TargetWidget = Target ? Target->GetCachedWidget() : nullptr;
    if (!bClosing && TargetWidget)
    {
        return FReply::Handled().SetUserFocus(TargetWidget.ToSharedRef(), EFocusCause::SetDirectly);
    }
    return FReply::Handled();
}

void UTerSkillScreenWidget::RestoreTreeFocus()
{
    // --- 화면 안(설명창 버튼 포함)에 포커스가 있으면 건드리지 않는다. 비용 버튼을 누르는 중에 포커스를 옮기면 길게 누르기가 끊긴다.
    if (bClosing || !IsActivated() || !SkillTree || HasFocusedDescendants() || HasAnyUserFocus())
    {
        return;
    }
    if (UWidget* Target = SkillTree->GetNavigationFocusTarget())
    {
        Target->SetFocus();
    }
}

void UTerSkillScreenWidget::NativeOnDeactivated()
{
    // --- 다른 UI로 넘어가거나 강제로 닫혀도 진행 중이던 길게 누르기를 취소한다.
    if (SkillDetail)
    {
        SkillDetail->EndHold();
    }
    bClosing = false;
    Super::NativeOnDeactivated();
}

void UTerSkillScreenWidget::HandleSkillsChanged()
{
    if (!bLearningFromScreen)
    {
        RefreshFromSkills();
    }
}

void UTerSkillScreenWidget::RefreshFromSkills()
{
    if (SkillTree)
    {
        SkillTree->RefreshSkillStates();
    }
    if (SkillDetail)
    {
        SkillDetail->Refresh();
    }
}

void UTerSkillScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    // --- 포커스가 화면 밖(게임 뷰포트 등)으로 빠지면 다음 프레임에 선택 노드로 되돌려 패드·키보드 이동을 유지한다.
    RestoreTreeFocus();
    UpdateDetailPlacement();
}

void UTerSkillScreenWidget::UpdateDetailPlacement()
{
    UCanvasPanelSlot* DetailSlot = DetailBox ? Cast<UCanvasPanelSlot>(DetailBox->Slot) : nullptr;
    const UWidget* Layer = DetailBox ? DetailBox->GetParent() : nullptr;
    if (!DetailSlot || !Layer || !SkillTree)
    {
        return;
    }
    // --- 설명창은 Focus 상태에서만 보인다(Idle 전체 보기에서는 숨긴다).
    FVector2D NodeMin, NodeMax;
    const bool bHasNode = SkillTree->GetViewMode() == ETerSkillTreeViewMode::Focus
        && SkillTree->GetSelectedNodeAbsoluteRect(NodeMin, NodeMax);
    // --- 표시·숨김은 애니메이션을 거친다. 숨기는 중에도 위치는 마지막 값을 유지한다.
    SetDetailShown(bHasNode);
    const FGeometry& LayerGeometry = Layer->GetCachedGeometry();
    const FVector2D LayerSize = LayerGeometry.GetLocalSize();
    if (!bHasNode || LayerSize.X <= 0.0)
    {
        return;
    }
    const FVector2D PanelSize = DetailBox->GetDesiredSize();
    const double Margin = DetailScreenMargin;
    if (DetailPlacement == ETerSkillDetailPlacement::Docked)
    {
        // --- 화면 한쪽 고정: 화면의 Anchor 지점에 패널의 같은 비율 지점을 맞추고 여백 안으로 자른다.
        const FVector2D Docked = LayerSize * DetailDockAnchor - PanelSize * DetailDockAnchor;
        const FVector2D DockedPosition(
            FMath::Clamp(Docked.X, Margin, FMath::Max(Margin, LayerSize.X - Margin - PanelSize.X)),
            FMath::Clamp(Docked.Y, Margin, FMath::Max(Margin, LayerSize.Y - Margin - PanelSize.Y)));
        if (!DockedPosition.Equals(LastDetailPosition, 0.5f))
        {
            LastDetailPosition = DockedPosition;
            DetailSlot->SetAutoSize(true);
            DetailSlot->SetPosition(DockedPosition);
        }
        return;
    }
    // --- 노드 위치는 줌·스크롤이 반영된 화면 좌표라 시점 전환 중에도 패널이 노드를 따라간다.
    const FVector2D Min = LayerGeometry.AbsoluteToLocal(NodeMin);
    const FVector2D Max = LayerGeometry.AbsoluteToLocal(NodeMax);
    const double Gap = DetailNodeGap;
    const double RightX = Max.X + Gap;
    const double LeftX = Min.X - Gap - PanelSize.X;
    const bool bRightFits = RightX + PanelSize.X <= LayerSize.X - Margin;
    const bool bLeftFits = LeftX >= Margin;
    double X = bDetailPreferRight
        ? (bRightFits || !bLeftFits ? RightX : LeftX)
        : (bLeftFits || !bRightFits ? LeftX : RightX);
    double Y = 0.5 * (Min.Y + Max.Y) - PanelSize.Y * DetailVerticalAnchor;
    X = FMath::Clamp(X, Margin, FMath::Max(Margin, LayerSize.X - Margin - PanelSize.X));
    Y = FMath::Clamp(Y, Margin, FMath::Max(Margin, LayerSize.Y - Margin - PanelSize.Y));
    const FVector2D Position(X, Y);
    // --- 위치가 바뀐 프레임에만 슬롯을 갱신해 레이아웃 무효화를 줄인다.
    if (!Position.Equals(LastDetailPosition, 0.5f))
    {
        LastDetailPosition = Position;
        DetailSlot->SetAutoSize(true);
        DetailSlot->SetPosition(Position);
    }
}

UWidget* UTerSkillScreenWidget::NativeGetDesiredFocusTarget() const
{
    return SkillTree ? SkillTree->GetNavigationFocusTarget() : nullptr;
}

void UTerSkillScreenWidget::HandleNodeSelected(UTerSkillNodeWidget* Node)
{
    if (SkillDetail)
    {
        SkillDetail->SetSkill(Node);
    }
}

void UTerSkillScreenWidget::HandleNodePressed(UTerSkillNodeWidget* Node)
{
    if (SkillDetail && SkillDetail->GetSkillNode() == Node)
    {
        SkillDetail->BeginHold();
    }
}

void UTerSkillScreenWidget::HandleLineReachedNode(UTerSkillNodeWidget* Node)
{
    if (SkillDetail && SkillDetail->GetSkillNode() == Node)
    {
        SkillDetail->Refresh();
    }
}

void UTerSkillScreenWidget::HandleNodeReleased(UTerSkillNodeWidget* Node)
{
    if (SkillDetail)
    {
        SkillDetail->EndHold();
    }
}

void UTerSkillScreenWidget::HandleLearnRequested(UTerSkillNodeWidget* Node)
{
    if (!Node)
    {
        return;
    }
    const APlayerState* PlayerState = GetOwningPlayerState();
    UTerSkillComponent* Skills = PlayerState ? PlayerState->FindComponentByClass<UTerSkillComponent>() : nullptr;
    FString Error = TEXT("Skill component unavailable.");
    bool bSaveRequested = false;
    // --- 트리 연결(부모 습득)은 UI에만 있으므로 상세 패널의 '배울 수 있음' 검사를 거친 요청만 여기 온다.
    bool bLearned = false;
    {
        // --- 직접 습득은 아래 습득 연출 경로로 갱신하므로 변경 알림은 무시한다.
        TGuardValue<bool> LearningGuard(bLearningFromScreen, true);
        bLearned = Skills && Skills->LearnSkill(Node->SkillTag, bSaveRequested, Error);
    }
    if (!bLearned)
    {
        UE_LOG(LogTer, Warning, TEXT("SkillScreen: could not learn %s: %s"), *Node->SkillTag.ToString(), *Error);
        TerSkillUI::PlaySound(this, LearnFailSound);
        OnSkillLearnFailed(Node, Error);
        return;
    }
    // --- 선이 차오르는 연출이 끝나면 노드 상태가 바뀌고, 그때 상세 패널도 갱신한다(HandleLineReachedNode).
    if (SkillTree)
    {
        SkillTree->RefreshSkillStates(true);
    }
    if (SkillDetail)
    {
        SkillDetail->EndHold();
        // --- 부모가 없는 노드는 들어오는 선이 없어 바로 상태가 바뀐다.
        if (Node->GetState() == ETerSkillNodeState::Learned)
        {
            SkillDetail->Refresh();
        }
    }
    TerSkillUI::PlaySound(this, LearnSuccessSound);
    OnSkillLearned(Node);
}
