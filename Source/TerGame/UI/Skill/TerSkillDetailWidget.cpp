#include "UI/Skill/TerSkillDetailWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Currency/TerCurrencyComponent.h"
#include "GameplayEffect.h"
#include "Engine/StreamableManager.h"
#include "Skill/TerSkillDefinition.h"
#include "UI/Skill/TerSkillNodeWidget.h"
#include "UI/Style/TerUIPanelFrame.h"
#include "UI/Viewmodel/TerSkillDetailViewModel.h"

void UTerSkillDetailWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    if (HoldProgress)
    {
        HoldProgress->SetFillColorAndOpacity(HoldFillColor);
    }
    if (IconImage)
    {
        IconImage->SetDesiredSizeOverride(FVector2D(IconSize, IconSize));
    }
    MoveContentIntoFrame();
}

void UTerSkillDetailWidget::MoveContentIntoFrame()
{
    static const FName FrameSlotName(TEXT("Slot_PanelContent"));
    UWidget* PanelContent = DetailFrame && WidgetTree ? WidgetTree->FindWidget(PanelContentName) : nullptr;
    if (!PanelContent || DetailFrame->GetContentForSlot(FrameSlotName) == PanelContent)
    {
        return;
    }
    // --- 프레임이 배경·모서리를 그리므로 원래 감싸던 컨테이너는 접는다.
    UPanelWidget* PreviousParent = PanelContent->GetParent();
    PanelContent->RemoveFromParent();
    DetailFrame->SetContentForSlot(FrameSlotName, PanelContent);
    if (PreviousParent)
    {
        PreviousParent->SetVisibility(ESlateVisibility::Collapsed);
    }
}

void UTerSkillDetailWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    ViewModel = NewObject<UTerSkillDetailViewModel>(this);
    const auto Changed = INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
        this, &ThisClass::HandleViewModelChanged);
    using FFields = UTerSkillDetailViewModel::FFieldNotificationClassDescriptor;
    for (const UE::FieldNotification::FFieldId& Field : {FFields::bHasSkill, FFields::Icon, FFields::IconTint,
        FFields::DisplayName, FFields::Description, FFields::PriceText, FFields::bShowPrice, FFields::bAffordable,
        FFields::ButtonText, FFields::bCanLearn, FFields::HoldProgress})
    {
        ViewModel->AddFieldValueChangedDelegate(Field, Changed);
    }
    OnSkillViewModelChanged(ViewModel);
    if (CostButton)
    {
        CostButton->OnPressed.AddDynamic(this, &ThisClass::HandleCostPressed);
        CostButton->OnReleased.AddDynamic(this, &ThisClass::HandleCostReleased);
    }
    SetSkill(nullptr);
}

void UTerSkillDetailWidget::SetSkill(UTerSkillNodeWidget* Node)
{
    if (Node != SkillNode)
    {
        EndHold();
    }
    SkillNode = Node;
    Refresh();
}

void UTerSkillDetailWidget::Refresh()
{
    if (!ViewModel)
    {
        return;
    }
    const UTerSkillDefinition* Definition = SkillNode ? SkillNode->GetSkillDefinition() : nullptr;
    const ETerSkillNodeState State = SkillNode ? SkillNode->GetState() : ETerSkillNodeState::Locked;
    FText ButtonLabel = FText::GetEmpty();
    if (Definition)
    {
        ButtonLabel = State == ETerSkillNodeState::Learned ? LearnedText
            : State == ETerSkillNodeState::Locked ? LockedText
            : !Definition->EffectClass ? NotReadyText
            : LearnText;
    }
    const FText PriceLabel = Definition ? FText::Format(CostFormat, FText::AsNumber(Definition->Price)) : FText::GetEmpty();
    {
        TGuardValue<bool> Guard(bPushingViewModel, true);
        ViewModel->SetSkill(Definition, State, SkillNode ? SkillNode->GetCategoryColor() : FLinearColor::White,
            CanAffordSkill(), ButtonLabel, PriceLabel);
    }
    ApplyViewModel();
    if (!ViewModel->bCanLearn)
    {
        EndHold();
    }
    OnSkillChanged(SkillNode, State, ViewModel->bCanLearn);
}

void UTerSkillDetailWidget::HandleViewModelChanged(UObject* Object, UE::FieldNotification::FFieldId Field)
{
    if (bPushingViewModel)
    {
        return;
    }
    if (Field == UTerSkillDetailViewModel::FFieldNotificationClassDescriptor::HoldProgress)
    {
        ApplyHoldProgress();
        return;
    }
    ApplyViewModel();
}

void UTerSkillDetailWidget::ApplyViewModel()
{
    if (!ViewModel)
    {
        return;
    }
    UTerSkillNodeWidget::ApplyIcon(IconImage, ViewModel->Icon, IconLoadHandle);
    if (IconImage)
    {
        IconImage->SetColorAndOpacity(ViewModel->IconTint);
    }
    if (NameText)
    {
        NameText->SetText(ViewModel->DisplayName);
    }
    if (DescriptionText)
    {
        DescriptionText->SetText(ViewModel->Description);
    }
    if (CostText)
    {
        CostText->SetText(ViewModel->ButtonText);
    }
    if (PriceText)
    {
        PriceText->SetVisibility(ViewModel->bShowPrice ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
        PriceText->SetText(ViewModel->PriceText);
        PriceText->SetColorAndOpacity(ViewModel->bAffordable ? CostColor : CostUnaffordableColor);
    }
    if (CostButton)
    {
        CostButton->SetIsEnabled(ViewModel->bCanLearn);
    }
    if (LearnHint)
    {
        LearnHint->SetVisibility(ViewModel->bCanLearn ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
    }
    ApplyHoldProgress();
}

void UTerSkillDetailWidget::ApplyHoldProgress()
{
    if (HoldProgress && ViewModel)
    {
        HoldProgress->SetPercent(ViewModel->HoldProgress);
    }
}

bool UTerSkillDetailWidget::CanLearn() const
{
    return ViewModel && ViewModel->bCanLearn;
}

bool UTerSkillDetailWidget::CanAffordSkill() const
{
    const UTerSkillDefinition* Definition = SkillNode ? SkillNode->GetSkillDefinition() : nullptr;
    if (!Definition || Definition->Price <= 0)
    {
        return true;
    }
    const UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this);
    return Currency && Currency->CanAffordNux(Definition->Price);
}

void UTerSkillDetailWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this))
    {
        Currency->OnNuxChanged.AddUniqueDynamic(this, &ThisClass::HandleNuxChanged);
    }
    Refresh();
}

void UTerSkillDetailWidget::NativeDestruct()
{
    // --- 화면에서 빠질 때 진행 중이던 길게 누르기를 취소한다.
    EndHold();
    if (IconLoadHandle)
    {
        IconLoadHandle->CancelHandle();
        IconLoadHandle.Reset();
    }
    if (UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this))
    {
        Currency->OnNuxChanged.RemoveDynamic(this, &ThisClass::HandleNuxChanged);
    }
    Super::NativeDestruct();
}

void UTerSkillDetailWidget::HandleNuxChanged(int32 OldNux, int32 NewNux)
{
    Refresh();
}

void UTerSkillDetailWidget::BeginHold()
{
    if (!CanLearn() || bHolding)
    {
        return;
    }
    bHolding = true;
    HoldElapsed = 0.0f;
    SetHoldProgress(0.0f);
    TerSkillUI::PlaySound(this, HoldStartSound);
}

void UTerSkillDetailWidget::EndHold()
{
    const bool bWasHolding = bHolding;
    bHolding = false;
    HoldElapsed = 0.0f;
    if (bWasHolding)
    {
        // --- 다 채워서 끝난 경우는 bHolding이 이미 false라 여기 오지 않는다(취소만 소리를 낸다).
        SetHoldProgress(0.0f);
        TerSkillUI::PlaySound(this, HoldCancelSound);
    }
}

void UTerSkillDetailWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (!bHolding)
    {
        return;
    }
    HoldElapsed += InDeltaTime;
    const float Progress = FMath::Clamp(HoldElapsed / HoldDuration, 0.0f, 1.0f);
    SetHoldProgress(Progress);
    if (Progress >= 1.0f)
    {
        // --- 다 채우면 한 번만 요청한다. 다시 배우려면 손을 뗐다가 다시 눌러야 한다.
        // --- 누르는 동안 재화·상태가 바뀌었을 수 있으므로 요청 직전에 다시 확인한다.
        Refresh();
        if (!CanLearn())
        {
            EndHold();
            return;
        }
        bHolding = false;
        HoldElapsed = 0.0f;
        OnLearnRequested.Broadcast(SkillNode);
    }
}

void UTerSkillDetailWidget::SetHoldProgress(float Progress)
{
    if (ViewModel)
    {
        ViewModel->SetHoldProgress(Progress);
    }
    OnHoldProgress(Progress);
}

void UTerSkillDetailWidget::HandleCostPressed()
{
    BeginHold();
}

void UTerSkillDetailWidget::HandleCostReleased()
{
    EndHold();
}
