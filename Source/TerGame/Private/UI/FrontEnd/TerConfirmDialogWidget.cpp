#include "UI/FrontEnd/TerConfirmDialogWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerConfirmDialogWidget)

#define LOCTEXT_NAMESPACE "Ter.ConfirmDialog"

UTerConfirmDialogWidget::UTerConfirmDialogWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Menu;
	SetIsFocusable(true);
}

void UTerConfirmDialogWidget::NativeConstruct()
{
	Super::NativeConstruct();
	ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleConfirm);
	CancelButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCancel);
	ConfirmHint->SetHint(ETerUIKeyHint::Confirm);
	CancelHint->SetHint(ETerUIKeyHint::Back);
	ConfirmHint->SetClickTarget(ConfirmButton);
	CancelHint->SetClickTarget(CancelButton);
}

void UTerConfirmDialogWidget::SetupDialog(const FTerUIDialogDescriptor& Descriptor)
{
	Super::SetupDialog(Descriptor);
	HeaderText->SetText(Descriptor.Header);
	BodyText->SetText(Descriptor.Body);
	ConfirmHint->SetLabel(Descriptor.ConfirmText.IsEmpty() ? LOCTEXT("Confirm", "확인") : Descriptor.ConfirmText);
	CancelHint->SetLabel(Descriptor.CancelText.IsEmpty() ? LOCTEXT("Cancel", "취소") : Descriptor.CancelText);
}

UWidget* UTerConfirmDialogWidget::NativeGetDesiredFocusTarget() const
{
	// Destructive actions (overwrite, quit) default to the safe choice.
	return CancelButton;
}

FReply UTerConfirmDialogWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		HandleCancel();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

bool UTerConfirmDialogWidget::NativeOnHandleBackAction()
{
	HandleCancel();
	return true;
}

void UTerConfirmDialogWidget::HandleConfirm()
{
	CloseDialog(ETerUIDialogResult::Confirmed);
}

void UTerConfirmDialogWidget::HandleCancel()
{
	CloseDialog(ETerUIDialogResult::Cancelled);
}

#undef LOCTEXT_NAMESPACE
