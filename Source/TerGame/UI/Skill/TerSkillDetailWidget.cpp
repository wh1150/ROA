#include "UI/Skill/TerSkillDetailWidget.h"

#include "Blueprint/WidgetTree.h"
#include "CommonRichTextBlock.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Curves/CurveFloat.h"
#include "Currency/TerCurrencyComponent.h"
#include "GameplayEffect.h"
#include "Engine/StreamableManager.h"
#include "Engine/AssetManager.h"
#include "GameFramework/PlayerState.h"
#include "Internationalization/Regex.h"
#include "Player/Tutorial/TerTutorialComponent.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/TerPlayerController.h"
#include "Skill/TerSkillDefinition.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "UI/Hint/TerKeyHintRichTextDecorator.h"
#include "UI/Skill/TerSkillNodeWidget.h"
#include "UI/Style/TerUIPanelFrame.h"
#include "UI/Viewmodel/TerSkillDetailViewModel.h"

namespace TerSkillUIMessages
{
    UE_DEFINE_GAMEPLAY_TAG(DetailSelectionChanged, "Ter.Message.UI.Skill.DetailSelectionChanged");
}

namespace TerSkillDetailWidgetPrivate
{
    FText FormatKeyHints(const FText& Text)
    {
        static const FRegexPattern Pattern(TEXT("(<key\\b[^<>]*?)([ \\t]*/>)(?:[ \\t]*([Xx][1-9][0-9]*)(?![A-Za-z0-9_]))?"));
        const FString Input = Text.ToString();
        FRegexMatcher Matcher(Pattern, Input);
        FString Result;
        int32 Cursor = 0;
        while (Matcher.FindNext())
        {
            Result += Input.Mid(Cursor, Matcher.GetMatchBeginning() - Cursor);
            const FString Count = Matcher.GetCaptureGroup(3);
            Result += Matcher.GetCaptureGroup(1);
            Result += TEXT(" skillcount=\"");
            Result += Count.IsEmpty() ? TEXT("1") : Count;
            Result += TEXT("\"/>");
            Cursor = Matcher.GetMatchEnding();
        }
        if (Cursor == 0)
        {
            return Text;
        }
        Result += Input.Mid(Cursor);
        return FText::FromString(MoveTemp(Result));
    }
}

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
        FFields::DisplayName, FFields::Description, FFields::KeyHintText, FFields::PriceText, FFields::bShowPrice, FFields::bAffordable,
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
        // --- 이전 노드 진행값을 새 상세 패널로 가져오지 않는다.
        ResetHold();
    }
    SkillNode = Node;
    Refresh();
}

void UTerSkillDetailWidget::HandleDetailSelection(FGameplayTag, const FTerSkillDetailSelectionMessage& Message)
{
    if (Message.Target == this)
    {
        SetSkill(Message.Node.Get());
    }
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
            : !CanLearnHere() ? RestOnlyText
            : LearnText;
    }
    const FText PriceLabel = Definition ? FText::Format(CostFormat, FText::AsNumber(Definition->Price)) : FText::GetEmpty();
    {
        TGuardValue<bool> Guard(bPushingViewModel, true);
        ViewModel->SetSkill(Definition, State, SkillNode ? SkillNode->GetCategoryColor() : FLinearColor::White,
            CanAffordSkill(), ButtonLabel, PriceLabel);
    }
    ApplyViewModel();
    const bool bCanLearn = CanLearn();
    if (!bCanLearn)
    {
        EndHold();
    }
    OnSkillChanged(SkillNode, State, bCanLearn);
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
    const bool bHasKeyHint = !ViewModel->KeyHintText.IsEmptyOrWhitespace();
    const ESlateVisibility KeyHintVisibility = bHasKeyHint
        ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
    if (KeyHintText)
    {
        KeyHintText->SetText(TerSkillDetailWidgetPrivate::FormatKeyHints(ViewModel->KeyHintText));
        KeyHintText->SetVisibility(KeyHintVisibility);
    }
    if (SkillKeyHintLayout)
    {
        SkillKeyHintLayout->SetVisibility(KeyHintVisibility);
    }
    if (CostText)
    {
        CostText->SetText(ViewModel->ButtonText);
    }
    // --- 이미 배운 스킬은 가격 대신 Learned Price Text("습득")를 보이고 화폐 아이콘은 숨긴다.
    const bool bLearned = SkillNode && SkillNode->GetSkillDefinition() && SkillNode->GetState() == ETerSkillNodeState::Learned;
    if (PriceText)
    {
        PriceText->SetVisibility(ViewModel->bShowPrice || bLearned ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
        PriceText->SetText(bLearned ? LearnedPriceText : ViewModel->PriceText);
        PriceText->SetColorAndOpacity(bLearned || ViewModel->bAffordable ? CostColor : CostUnaffordableColor);
    }
    if (PriceIcon)
    {
        PriceIcon->SetVisibility(ViewModel->bShowPrice && !bLearned ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        PriceIcon->SetColorAndOpacity(ViewModel->bAffordable ? CostColor : CostUnaffordableColor);
    }
    const bool bCanLearn = CanLearn();
    if (CostButton)
    {
        CostButton->SetIsEnabled(bCanLearn);
    }
    if (LearnHint)
    {
        if (!bLearnHintBlinking)
        {
            LearnHint->SetVisibility(bCanLearn && !bLearnHintCompleted
                ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
        }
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
    if (!ViewModel || !ViewModel->bCanLearn || !SkillNode || !CanLearnHere())
    {
        return false;
    }
    const APlayerState* PlayerState = GetOwningPlayerState();
    const UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr;
    return !Tutorial || Tutorial->IsUIActionAllowed(TerMenuAccessTags::Action_SkillLearn, SkillNode->SkillTag.GetTagName());
}

bool UTerSkillDetailWidget::CanLearnHere() const
{
    const ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>();
    return Controller && Controller->CanLearnSkills();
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
    if (KeyHintText)
    {
        const auto& EntryClass = GetDefault<UTerKeyHintRichTextDecorator>()->SkillKeyHintClass;
        if (!EntryClass.IsNull())
        {
            SkillKeyHintClassLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
                EntryClass.ToSoftObjectPath(), FStreamableDelegate::CreateUObject(
                    static_cast<URichTextBlock*>(KeyHintText.Get()), &URichTextBlock::RefreshTextLayout));
        }
    }
    if (UGameplayMessageSubsystem::HasInstance(this))
    {
        DetailSelectionListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerSkillDetailSelectionMessage>(
            TerSkillUIMessages::DetailSelectionChanged, this, &ThisClass::HandleDetailSelection);
    }
    if (const UTerKeyHintWidget* HintWidget = Cast<UTerKeyHintWidget>(LearnHint))
    {
        if (UButton* HintButton = HintWidget->GetKeyHintButton())
        {
            HintButton->OnPressed.AddUniqueDynamic(this, &ThisClass::HandleCostPressed);
            HintButton->OnReleased.AddUniqueDynamic(this, &ThisClass::HandleCostReleased);
        }
    }
    if (!HoldReturnCurve.IsNull() && !HoldReturnCurveLoadHandle)
    {
        HoldReturnCurveLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(HoldReturnCurve.ToSoftObjectPath());
    }
    if (UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this))
    {
        Currency->OnNuxChanged.AddUniqueDynamic(this, &ThisClass::HandleNuxChanged);
    }
    Refresh();
}

void UTerSkillDetailWidget::NativeDestruct()
{
    DetailSelectionListener.Unregister();
    if (SkillKeyHintClassLoadHandle)
    {
        SkillKeyHintClassLoadHandle->CancelHandle();
        SkillKeyHintClassLoadHandle.Reset();
    }
    // --- 닫힌 화면에는 복귀 연출을 남기지 않는다.
    ResetHold();
    if (HoldReturnCurveLoadHandle)
    {
        HoldReturnCurveLoadHandle->CancelHandle();
        HoldReturnCurveLoadHandle.Reset();
    }
    if (IconLoadHandle)
    {
        IconLoadHandle->CancelHandle();
        IconLoadHandle.Reset();
    }
    if (UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this))
    {
        Currency->OnNuxChanged.RemoveDynamic(this, &ThisClass::HandleNuxChanged);
    }
    if (const UTerKeyHintWidget* HintWidget = Cast<UTerKeyHintWidget>(LearnHint))
    {
        if (UButton* HintButton = HintWidget->GetKeyHintButton())
        {
            HintButton->OnPressed.RemoveDynamic(this, &ThisClass::HandleCostPressed);
            HintButton->OnReleased.RemoveDynamic(this, &ThisClass::HandleCostReleased);
        }
    }
    Super::NativeDestruct();
}

void UTerSkillDetailWidget::HandleNuxChanged(int32 OldNux, int32 NewNux)
{
    Refresh();
}

void UTerSkillDetailWidget::BeginHold()
{
    if (!CanLearn() || bHolding || bLearnHintCompleted)
    {
        return;
    }
    bHolding = true;
    bReturningHold = false;
    ActiveHoldReturnCurve = nullptr;
    HoldElapsed = (ViewModel ? ViewModel->HoldProgress : 0.0f) * FMath::Max(HoldDuration, KINDA_SMALL_NUMBER);
    TerSkillUI::PlaySound(this, HoldStartSound);
}

void UTerSkillDetailWidget::EndHold()
{
    const bool bWasHolding = bHolding;
    bHolding = false;
    HoldElapsed = 0.0f;
    // --- 반복 해제/Refresh는 진행 중인 복귀의 시작점을 다시 잡지 않는다.
    if (!bReturningHold && ViewModel && ViewModel->HoldProgress > 0.0f)
    {
        HoldReturnStart = ViewModel->HoldProgress;
        // --- 복귀 도중 비동기 로드 완료로 곡선이 바뀌지 않도록 시작 시점에 고정한다.
        ActiveHoldReturnCurve = HoldReturnCurve.Get();
        HoldReturnElapsed = 0.0f;
        bReturningHold = HoldReturnDuration > 0.0f;
        if (!bReturningHold)
        {
            SetHoldProgress(0.0f);
            ActiveHoldReturnCurve = nullptr;
        }
    }
    if (bWasHolding)
    {
        // --- 다 채워서 끝난 경우는 bHolding이 이미 false라 여기 오지 않는다(취소만 소리를 낸다).
        TerSkillUI::PlaySound(this, HoldCancelSound);
    }
}

void UTerSkillDetailWidget::PlayLearnHintCompletion()
{
    bLearnHintCompleted = true;
    if (!LearnHint)
    {
        return;
    }

    if (UTerKeyHintWidget* HintWidget = Cast<UTerKeyHintWidget>(LearnHint))
    {
        HintWidget->SetProgress(1.0f);
    }
    LearnHintOriginalOpacity = LearnHint->GetRenderOpacity();
    LearnHintBlinkElapsed = 0.0f;
    bLearnHintBlinking = LearnHintBlinkDuration > 0.0f;
    LearnHint->SetVisibility(bLearnHintBlinking ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}

void UTerSkillDetailWidget::ResetHold()
{
    if (bLearnHintBlinking && LearnHint)
    {
        LearnHint->SetRenderOpacity(LearnHintOriginalOpacity);
        LearnHint->SetVisibility(ESlateVisibility::Hidden);
    }
    bLearnHintBlinking = false;
    bLearnHintCompleted = false;
    bHolding = false;
    bReturningHold = false;
    HoldElapsed = 0.0f;
    HoldReturnElapsed = 0.0f;
    ActiveHoldReturnCurve = nullptr;
    SetHoldProgress(0.0f);
}

void UTerSkillDetailWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (bLearnHintBlinking)
    {
        LearnHintBlinkElapsed += InDeltaTime;
        if (LearnHintBlinkElapsed >= LearnHintBlinkDuration)
        {
            bLearnHintBlinking = false;
            LearnHint->SetVisibility(ESlateVisibility::Hidden);
            LearnHint->SetRenderOpacity(LearnHintOriginalOpacity);
        }
        else
        {
            UTerUIEffectLibrary::ApplyOpacity(LearnHint, LearnHintOriginalOpacity * UTerUIEffectLibrary::GetToggleBlink(
                LearnHintBlinkElapsed / LearnHintBlinkDuration, LearnHintBlinkCount));
        }
    }
    if (bReturningHold)
    {
        HoldReturnElapsed += InDeltaTime;
        const float Time = HoldReturnDuration > 0.0f ? FMath::Clamp(HoldReturnElapsed / HoldReturnDuration, 0.0f, 1.0f) : 1.0f;
        const float Alpha = Time >= 1.0f ? 1.0f : FMath::Clamp(ActiveHoldReturnCurve
            ? ActiveHoldReturnCurve->GetFloatValue(Time) : FMath::SmoothStep(0.0f, 1.0f, Time), 0.0f, 1.0f);
        SetHoldProgress(FMath::Lerp(HoldReturnStart, 0.0f, Alpha));
        bReturningHold = Time < 1.0f;
        if (!bReturningHold)
        {
            ActiveHoldReturnCurve = nullptr;
        }
    }
    if (!bHolding)
    {
        return;
    }
    HoldElapsed += InDeltaTime;
    const float Progress = FMath::Clamp(HoldElapsed / FMath::Max(HoldDuration, KINDA_SMALL_NUMBER), 0.0f, 1.0f);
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
    // --- 길게 누르기 진행도를 키 힌트(LearnHint)에도 넘긴다. 커브는 키 힌트의 Progress Curve가 적용한다.
    if (UTerKeyHintWidget* HintWidget = Cast<UTerKeyHintWidget>(LearnHint))
    {
        HintWidget->SetProgress(bLearnHintBlinking ? 1.0f : Progress);
    }
    OnHoldProgressChanged.Broadcast(SkillNode, Progress);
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
