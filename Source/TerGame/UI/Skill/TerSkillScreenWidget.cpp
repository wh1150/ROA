#include "UI/Skill/TerSkillScreenWidget.h"

#include "Algo/Find.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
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
    HandleSkillsChanged();
    // --- 열 때는 항상 트리 전체 보기로 시작한다.
    if (SkillTree)
    {
        SkillTree->PlayOpenIntro();
    }
}

void UTerSkillScreenWidget::HandleBack()
{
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
    if (SkillDetail)
    {
        SkillDetail->EndHold();
    }
    DeactivateWidget();
}

FReply UTerSkillScreenWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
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
    if (SkillTree)
    {
        SkillTree->OnSkillNodeSelected.AddDynamic(this, &ThisClass::HandleNodeSelected);
        SkillTree->OnSkillNodePressed.AddDynamic(this, &ThisClass::HandleNodePressed);
        SkillTree->OnSkillNodeReleased.AddDynamic(this, &ThisClass::HandleNodeReleased);
    }
    if (SkillDetail)
    {
        SkillDetail->OnLearnRequested.AddDynamic(this, &ThisClass::HandleLearnRequested);
        // --- 트리는 Pre Construct에서 이미 첫 노드를 골랐을 수 있다.
        SkillDetail->SetSkill(SkillTree ? SkillTree->GetSelectedNode() : nullptr);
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
    if (!Skills || !Skills->LearnSkill(Node->SkillTag, bSaveRequested, Error))
    {
        UE_LOG(LogTer, Warning, TEXT("SkillScreen: could not learn %s: %s"), *Node->SkillTag.ToString(), *Error);
        OnSkillLearnFailed(Node, Error);
        return;
    }
    if (SkillTree)
    {
        SkillTree->RefreshSkillStates();
    }
    if (SkillDetail)
    {
        SkillDetail->Refresh();
    }
    OnSkillLearned(Node);
}

void UTerSkillScreenWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (UTerSkillComponent* Skills = GetOwningPlayerState() ? GetOwningPlayerState()->FindComponentByClass<UTerSkillComponent>() : nullptr)
    {
        SkillsChangedHandle = Skills->OnSkillsChanged.AddUObject(this, &ThisClass::HandleSkillsChanged);
    }
    HandleSkillsChanged();
}

void UTerSkillScreenWidget::NativeDestruct()
{
    if (SkillDetail) SkillDetail->EndHold();
    if (UTerSkillComponent* Skills = GetOwningPlayerState() ? GetOwningPlayerState()->FindComponentByClass<UTerSkillComponent>() : nullptr)
    {
        Skills->OnSkillsChanged.Remove(SkillsChangedHandle);
    }
    SkillsChangedHandle.Reset();
    Super::NativeDestruct();
}

void UTerSkillScreenWidget::NativeOnDeactivated()
{
    if (SkillDetail) SkillDetail->EndHold();
    Super::NativeOnDeactivated();
}

void UTerSkillScreenWidget::HandleSkillsChanged()
{
    if (SkillTree) SkillTree->RefreshSkillStates();
    if (SkillDetail) SkillDetail->Refresh();
}
