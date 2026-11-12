#include "UI/Popup/TerPopupDialogWidget.h"

#include "CommonTextBlock.h"
#include "Components/Button.h"
#include "TerLogChannels.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPopupDialogWidget)

#define LOCTEXT_NAMESPACE "Ter.PopupDialog"

UTerPopupDialogWidget::UTerPopupDialogWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Menu;
	SetIsFocusable(true);
}

void UTerPopupDialogWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ConfirmButton)
	{
		ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleConfirmClicked);
	}

	if (ConfirmHint)
	{
		ConfirmHint->SetHint(ETerUIKeyHint::Confirm);
	}

	if (BackHint)
	{
		BackHint->SetHint(ETerUIKeyHint::Back);
	}
}

void UTerPopupDialogWidget::ShowPopup(FName PopupId)
{
	FTerUIDialogDescriptor Descriptor;
	Descriptor.ConfirmText = LOCTEXT("Confirm", "확인");
	Descriptor.CancelText = LOCTEXT("Close", "닫기");

	const FTerPopupContentRow* Row = nullptr;
	if (ContentTable)
	{
		Row = ContentTable->FindRow<FTerPopupContentRow>(PopupId, TEXT("TerPopupDialog"), false);
	}

	if (Row)
	{
		Descriptor.Header = Row->Title;
		Descriptor.Body = Row->Body;
	}
	else
	{
		// 문구가 없어도 팝업은 띄우고 닫을 수 있어야 한다. 그렇지 않으면 이벤트가 일시정지 상태로 남는다.
		UE_LOG(LogTer, Warning, TEXT("Popup '%s': no row in content table '%s'."),
			*PopupId.ToString(),
			*GetNameSafe(ContentTable));
		Descriptor.Header = FText::FromName(PopupId);
	}

	bDismissed = false;
	SetupDialog(Descriptor);
}

void UTerPopupDialogWidget::SetupDialog(const FTerUIDialogDescriptor& Descriptor)
{
	Super::SetupDialog(Descriptor);

	if (HeaderText)
	{
		HeaderText->SetText(Descriptor.Header);
	}

	if (BodyText)
	{
		BodyText->SetText(Descriptor.Body);
	}

	if (ConfirmHint)
	{
		ConfirmHint->SetLabel(Descriptor.ConfirmText);
	}

	if (BackHint)
	{
		BackHint->SetLabel(Descriptor.CancelText);
	}
}

void UTerPopupDialogWidget::RequestDismiss(ETerUIDialogResult Result)
{
	if (bDismissed)
	{
		return;
	}

	bDismissed = true;
	OnPopupDismissed.Broadcast(this);
	CloseDialog(Result);
}

void UTerPopupDialogWidget::CloseWithoutDismiss()
{
	bDismissed = true;
	DeactivateWidget();
}

void UTerPopupDialogWidget::NativeDestruct()
{
	// 확인·뒤로가 아닌 경로(레이어 정리, 다른 코드의 제거)로 빠져도 요청 쪽이 일시정지를 풀 수 있게 알린다.
	// 스택에서 덮인 위젯은 해체되지 않으므로 여기로 오지 않는다.
	if (!bDismissed)
	{
		UE_LOG(LogTer, Warning, TEXT("Popup '%s' was removed without user input; reporting it as closed."),
			*GetName());
		bDismissed = true;
		OnPopupDismissed.Broadcast(this);
	}

	Super::NativeDestruct();
}

UWidget* UTerPopupDialogWidget::NativeGetDesiredFocusTarget() const
{
	return ConfirmButton;
}

FReply UTerPopupDialogWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		RequestDismiss(ETerUIDialogResult::Cancelled);
		return FReply::Handled();
	}

	if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom)
	{
		RequestDismiss(ETerUIDialogResult::Confirmed);
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(Geometry, Event);
}

bool UTerPopupDialogWidget::NativeOnHandleBackAction()
{
	RequestDismiss(ETerUIDialogResult::Cancelled);
	return true;
}

void UTerPopupDialogWidget::HandleConfirmClicked()
{
	RequestDismiss(ETerUIDialogResult::Confirmed);
}

#undef LOCTEXT_NAMESPACE
