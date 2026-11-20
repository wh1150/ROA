#include "UI/FrontEnd/TerConfirmDialogWidget.h"

#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"

#include "Player/Input/TerUIInput.h"
#include "Player/TerPlayerTags.h"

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
	ConfirmHint->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleConfirm);
	CancelHint->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCancel);
	ConfirmHint->SetHint(ETerUIKeyHint::Confirm);
	CancelHint->SetHint(ETerUIKeyHint::Back);
	// --- 모달의 확인/취소는 패드와 키보드 탐색 대상이다. 일반 하단 안내의 기본값은 유지한다.
	for (UTerKeyHintWidget* Hint : {ConfirmHint.Get(), CancelHint.Get()})
	{
		Hint->SetIsFocusable(true);
	}
	if (const UPanelWidget* Layout = ConfirmHint->GetParent())
	{
		TArray<UWidget*, TInlineAllocator<2>> Buttons;
		for (int32 Index = 0; Index < Layout->GetChildrenCount(); ++Index)
		{
			UWidget* Button = Layout->GetChildAt(Index);
			if ((Button == ConfirmHint.Get() || Button == CancelHint.Get()) && Button->IsVisible() && Button->GetIsEnabled())
			{
				Buttons.Add(Button);
			}
		}
		for (int32 Index = 0; Index < Buttons.Num(); ++Index)
		{
			Buttons[Index]->SetNavigationRuleExplicit(EUINavigation::Left, Buttons[(Index + Buttons.Num() - 1) % Buttons.Num()]);
			Buttons[Index]->SetNavigationRuleExplicit(EUINavigation::Right, Buttons[(Index + 1) % Buttons.Num()]);
		}
	}
}

void UTerConfirmDialogWidget::NativeDestruct()
{
	ConfirmHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleConfirm);
	CancelHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleCancel);
	Super::NativeDestruct();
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
	return CancelHint;
}

FReply UTerConfirmDialogWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Confirm, Key))
	{
		if (!Event.IsRepeat())
		{
			APlayerController* Player = GetOwningPlayer();
			if (Player && (ConfirmHint->HasUserFocus(Player) || ConfirmHint->HasUserFocusedDescendants(Player)))
			{
				HandleConfirm();
			}
			else
			{
				HandleCancel();
			}
		}
		return FReply::Handled();
	}
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Back, Key))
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
