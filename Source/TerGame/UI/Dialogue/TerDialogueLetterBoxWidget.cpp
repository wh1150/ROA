#include "UI/Dialogue/TerDialogueLetterBoxWidget.h"

#include "Blueprint/WidgetTree.h"
#include "CommonTextBlock.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/InputSettings.h"
#include "UI/Style/TerUIStyleSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialogueLetterBoxWidget)

void UTerDialogueLetterBoxChoiceButton::BindChoice(UTerDialoguePresentationController* InController,
	FGuid InPresentationId, FName InChoiceId)
{
	Controller = InController; PresentationId = InPresentationId; ChoiceId = InChoiceId;
	OnClicked.AddUniqueDynamic(this, &ThisClass::HandleClicked);
}

void UTerDialogueLetterBoxChoiceButton::HandleClicked()
{
	if (IsValid(Controller)) { Controller->ChooseChoice(PresentationId, ChoiceId); }
}

UTerDialogueLetterBoxWidget::UTerDialogueLetterBoxWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Menu;
	GameMouseCaptureMode = EMouseCaptureMode::NoCapture;
	SetIsFocusable(true);
}

void UTerDialogueLetterBoxWidget::Unbind()
{
	if (IsValid(Controller)) { Controller->OnPresentationChanged.RemoveDynamic(this, &ThisClass::HandlePresentation); }
}

void UTerDialogueLetterBoxWidget::SetPresentationController(UTerDialoguePresentationController* InController)
{
	if (Controller != InController) { LastLineText = FText(); LastLineSpeakerName = FText(); }
	Unbind(); Controller = InController;
	if (!bConstructed) { return; }
	if (IsValid(Controller))
	{
		Controller->OnPresentationChanged.AddUniqueDynamic(this, &ThisClass::HandlePresentation);
		const auto Copy = Controller->GetPresentation(); HandlePresentation(Copy);
	}
	else { HandlePresentation(FTerDialoguePresentationState()); }
}

void UTerDialogueLetterBoxWidget::NativeConstruct()
{
	// Older Blueprint defaults may still have GameAndMenu / non-focusable values.
	InputConfig = ETerUIWidgetInputMode::Menu;
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
	Super::NativeConstruct(); bConstructed = true;
	ResolveChoiceTextStyle();
	SetPresentationController(Controller);
}

void UTerDialogueLetterBoxWidget::NativeDestruct()
{
	bConstructed = false; Unbind(); ChoiceLabels.Reset();
	if (ChoiceTextStyleLoadHandle.IsValid() && !ChoiceTextStyleLoadHandle->HasLoadCompleted())
	{
		ChoiceTextStyleLoadHandle->CancelHandle();
	}
	ChoiceTextStyleLoadHandle.Reset();
	Super::NativeDestruct();
}

void UTerDialogueLetterBoxWidget::ResolveChoiceTextStyle()
{
	if (ChoiceTextStyle) { return; }
	const TSoftClassPtr<UCommonTextStyle>& Style = UTerUIStyleSettings::Get().BodyTextStyle;
	if (UClass* LoadedStyle = Style.Get())
	{
		ChoiceTextStyle = LoadedStyle;
	}
	else if (!Style.IsNull() && !ChoiceTextStyleLoadHandle.IsValid())
	{
		ChoiceTextStyleLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			Style.ToSoftObjectPath(),
			FStreamableDelegate::CreateUObject(this, &ThisClass::HandleChoiceTextStyleLoaded));
	}
}

void UTerDialogueLetterBoxWidget::HandleChoiceTextStyleLoaded()
{
	ChoiceTextStyleLoadHandle.Reset();
	ChoiceTextStyle = UTerUIStyleSettings::Get().BodyTextStyle.Get();
	if (!ChoiceTextStyle) { return; }
	for (UCommonTextBlock* Label : ChoiceLabels)
	{
		if (Label) { Label->SetStyle(ChoiceTextStyle); }
	}
}

void UTerDialogueLetterBoxWidget::HandlePresentation(const FTerDialoguePresentationState& Data)
{
	if (!bConstructed) { return; }
	if (IsValid(Controller))
	{
		const auto& Current = Controller->GetPresentation();
		if (Current.PresentationId != Data.PresentationId || Current.Phase != Data.Phase
			|| Current.RevealedGraphemes != Data.RevealedGraphemes) { return; }
	}
	else if (Data.Phase != ETerDialoguePresentationPhase::None) { return; }
	const bool bNewDisplay = DisplayedId != Data.PresentationId;
	DisplayedId = Data.PresentationId;
	if (Data.Phase == ETerDialoguePresentationPhase::Line)
	{ LastLineText = Data.Line.Content; LastLineSpeakerName = Data.Line.SpeakerDisplayName; }
	if (Data.Phase == ETerDialoguePresentationPhase::Choices && Data.Line.PresentationId.IsValid())
	{ LastLineText = Data.Line.Content; LastLineSpeakerName = Data.Line.SpeakerDisplayName; }
	if (Data.Phase == ETerDialoguePresentationPhase::None)
	{
		const auto* Runner = IsValid(Controller) ? Controller->GetRunner() : nullptr;
		if (!Runner || Runner->GetState() == ETerDialogueRunnerState::Stopped
			|| Runner->GetState() == ETerDialogueRunnerState::Completed || Runner->GetState() == ETerDialogueRunnerState::Failed)
		{ LastLineText = FText(); LastLineSpeakerName = FText(); }
	}
	DialogueText->SetText(Data.Phase == ETerDialoguePresentationPhase::Choices ? LastLineText : Data.VisibleText);
	if (DialogueSpeakerName)
	{
		const FText Name = Data.Phase == ETerDialoguePresentationPhase::Choices ? LastLineSpeakerName
			: Data.Phase == ETerDialoguePresentationPhase::Line ? Data.Line.SpeakerDisplayName : FText();
		DialogueSpeakerName->SetText(Name);
		DialogueSpeakerName->SetVisibility(Name.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	DialogueChoices->SetVisibility(Data.Phase == ETerDialoguePresentationPhase::Choices ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (bNewDisplay)
	{
		ChoiceLabels.Reset();
		DialogueChoices->ClearChildren();
		for (const auto& Choice : Data.Choices.Choices)
		{
			auto* Button = WidgetTree->ConstructWidget<UTerDialogueLetterBoxChoiceButton>();
			auto* Label = WidgetTree->ConstructWidget<UCommonTextBlock>(); Label->SetText(Choice.Label);
			if (ChoiceTextStyle) { Label->SetStyle(ChoiceTextStyle); }
			ChoiceLabels.Add(Label);
			Label->SetAutoWrapText(true); Label->SetJustification(ETextJustify::Right);
			Button->AddChild(Label); Button->BindChoice(Controller, Data.PresentationId, Choice.ChoiceId);
			auto* ChoiceSlot = DialogueChoices->AddChildToVerticalBox(Button);
			ChoiceSlot->SetPadding(FMargin(0, 4)); ChoiceSlot->SetHorizontalAlignment(HAlign_Fill);
		}
		if (IsActivated() && GetOwningPlayer()) { if (UWidget* Target = NativeGetDesiredFocusTarget()) { Target->SetUserFocus(GetOwningPlayer()); } }
	}
}

bool UTerDialogueLetterBoxWidget::HandleAdvanceInput(bool bRepeat)
{
	if (!bConstructed || !IsActivated() || !IsValid(Controller)) { return false; }
	const auto& Current = Controller->GetPresentation();
	if (auto* Runner = Controller->GetRunner(); Runner && Runner->IsSkipScopeActive())
	{ return !bRepeat && Runner->RequestActionSkip(false); }
	if (Current.PresentationId != DisplayedId || Current.Phase != ETerDialoguePresentationPhase::Line
		|| Current.Line.AdvancePolicy != ETerDialogueAdvancePolicy::Manual) { return false; }
	// Consume key repeats without advancing; a held key must not skip subsequent lines.
	if (!bRepeat) { Controller->RequestAdvance(DisplayedId); }
	return true;
}

FReply UTerDialogueLetterBoxWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// Preserve console/menu and OS shortcuts; movement/axis changes are not presses.
	if (InKeyEvent.GetKey() != EKeys::Escape && !GetDefault<UInputSettings>()->ConsoleKeys.Contains(InKeyEvent.GetKey())
		&& !InKeyEvent.IsControlDown() && !InKeyEvent.IsAltDown() && !InKeyEvent.IsCommandDown()
		&& HandleAdvanceInput(InKeyEvent.IsRepeat())) { return FReply::Handled(); }
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply UTerDialogueLetterBoxWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (HandleAdvanceInput()) { return FReply::Handled(); }
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply UTerDialogueLetterBoxWidget::NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (HandleAdvanceInput()) { return FReply::Handled(); }
	return Super::NativeOnMouseButtonDoubleClick(InGeometry, InMouseEvent);
}

UWidget* UTerDialogueLetterBoxWidget::NativeGetDesiredFocusTarget() const
{
	if (DialogueChoices && DialogueChoices->GetChildrenCount() > 0 && DialogueChoices->GetVisibility() == ESlateVisibility::Visible)
	{ return DialogueChoices->GetChildAt(0); }
	return IsValid(Controller) && Controller->GetPresentation().Phase == ETerDialoguePresentationPhase::Line
		? const_cast<UTerDialogueLetterBoxWidget*>(this) : nullptr;
}
