#include "UI/FrontEnd/TerSystemMenuWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Player/TerPlayerController.h"
#include "UI/FrontEnd/TerConfirmDialogWidget.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerMainMenuWidget.h"
#include "UI/FrontEnd/TerSaveSlotPopupWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSystemMenuWidget)

#define LOCTEXT_NAMESPACE "Ter.SystemMenu"

UTerSystemMenuWidget::UTerSystemMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Menu;
	SetIsFocusable(true);
}

void UTerSystemMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenSave);
	LoadButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenLoad);
	OptionsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenOptions);
	TitleButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ReturnToTitle);
	QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::QuitGame);
	if (BackHint) { BackHint->SetHint(ETerUIKeyHint::Back); BackHint->SetLabel(LOCTEXT("Back", "뒤로")); }
	if (ConfirmHint) { ConfirmHint->SetHint(ETerUIKeyHint::Confirm); ConfirmHint->SetLabel(LOCTEXT("Select", "선택")); }
}

void UTerSystemMenuWidget::NativeDestruct()
{
	CloseChildren();
	Super::NativeDestruct();
}

UWidget* UTerSystemMenuWidget::NativeGetDesiredFocusTarget() const
{
	// Keep the focused button when CommonUI refocuses on an input method change (see UTerPauseMenuWidget).
	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		for (UButton* Button : {SaveButton.Get(), LoadButton.Get(), OptionsButton.Get(), TitleButton.Get(), QuitButton.Get()})
		{
			if (Button && Button->HasUserFocus(PlayerController)) { return Button; }
		}
	}
	return LastFocusedButton.IsValid() ? LastFocusedButton.Get() : SaveButton.Get();
}

FReply UTerSystemMenuWidget::NativeOnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event)
{
	// Same as the pause panel: never leave focus on the panel itself, where no button can be entered.
	if (UWidget* FocusTarget = NativeGetDesiredFocusTarget())
	{
		FocusTarget->SetUserFocus(GetOwningPlayer());
		return FReply::Handled();
	}
	return Super::NativeOnFocusReceived(Geometry, Event);
}

FReply UTerSystemMenuWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		CloseMenu();
		return FReply::Handled();
	}
	if (Key == EKeys::Gamepad_Special_Right)
	{
		if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()))
		{
			PlayerController->ClosePauseMenu();
			return FReply::Handled();
		}
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

bool UTerSystemMenuWidget::NativeOnHandleBackAction()
{
	CloseMenu();
	return true;
}

void UTerSystemMenuWidget::CloseChildren()
{
	if (PendingDialog)
	{
		PendingDialog->OnDialogClosed.RemoveDynamic(this, &ThisClass::HandleConfirmResult);
		PendingDialog->DeactivateWidget();
		PendingDialog = nullptr;
	}
	if (SlotPopup)
	{
		SlotPopup->OnClosed.RemoveDynamic(this, &ThisClass::HandleSlotPopupClosed);
		SlotPopup->ClosePopup();
		SlotPopup = nullptr;
	}
	if (SettingsPanel)
	{
		SettingsPanel->OnClosed.RemoveDynamic(this, &ThisClass::HandleSettingsClosed);
		SettingsPanel->CloseSettings();
		SettingsPanel = nullptr;
	}
	PendingAction = EPendingAction::None;
}

void UTerSystemMenuWidget::CloseMenu()
{
	CloseChildren();
	DeactivateWidget();
	OnClosed.Broadcast();
}

void UTerSystemMenuWidget::OpenOptions()
{
	UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!SettingsWidgetClass || SettingsPanel || !Manager) { return; }
	LastFocusedButton = OptionsButton;
	SettingsPanel = Cast<UTerSettingsWidget>(Manager->PushWidgetForPlayer(GetOwningLocalPlayer(), UITags::UI_Layer_Menu, SettingsWidgetClass));
	if (SettingsPanel) { SettingsPanel->OnClosed.AddUniqueDynamic(this, &ThisClass::HandleSettingsClosed); }
}

void UTerSystemMenuWidget::HandleSettingsClosed()
{
	if (SettingsPanel) { SettingsPanel->OnClosed.RemoveDynamic(this, &ThisClass::HandleSettingsClosed); }
	SettingsPanel = nullptr;
	if (UWidget* FocusTarget = NativeGetDesiredFocusTarget()) { FocusTarget->SetUserFocus(GetOwningPlayer()); }
}

void UTerSystemMenuWidget::OpenSlotPopup(const bool bSaveMode)
{
	UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!SaveSlotPopupClass || SlotPopup || !Manager) { return; }
	LastFocusedButton = bSaveMode ? SaveButton.Get() : LoadButton.Get();
	SlotPopup = Cast<UTerSaveSlotPopupWidget>(Manager->PushWidgetForPlayer(GetOwningLocalPlayer(), UITags::UI_Layer_Modal, SaveSlotPopupClass));
	if (!SlotPopup) { return; }
	SlotPopup->OnClosed.AddUniqueDynamic(this, &ThisClass::HandleSlotPopupClosed);
	SlotPopup->SetupSlots(bSaveMode);
}

void UTerSystemMenuWidget::HandleSlotPopupClosed()
{
	if (SlotPopup) { SlotPopup->OnClosed.RemoveDynamic(this, &ThisClass::HandleSlotPopupClosed); }
	SlotPopup = nullptr;
	if (UWidget* FocusTarget = NativeGetDesiredFocusTarget()) { FocusTarget->SetUserFocus(GetOwningPlayer()); }
}

void UTerSystemMenuWidget::RequestConfirmation(const EPendingAction Action)
{
	UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (PendingDialog || !Manager || !ConfirmDialogClass) { return; }
	LastFocusedButton = Action == EPendingAction::Quit ? QuitButton.Get() : TitleButton.Get();
	PendingDialog = Cast<UTerConfirmDialogWidget>(Manager->PushWidgetForPlayer(GetOwningLocalPlayer(), UITags::UI_Layer_Modal, ConfirmDialogClass));
	if (!PendingDialog) { return; }
	PendingAction = Action;
	FTerUIDialogDescriptor Descriptor;
	if (Action == EPendingAction::Quit)
	{
		Descriptor.Header = LOCTEXT("QuitHeader", "게임 종료");
		Descriptor.Body = LOCTEXT("QuitBody", "게임을 종료할까요? 저장하지 않은 진행 상황은 사라집니다.");
		Descriptor.ConfirmText = LOCTEXT("QuitConfirm", "종료");
	}
	else
	{
		Descriptor.Header = LOCTEXT("TitleHeader", "타이틀로 돌아가기");
		Descriptor.Body = LOCTEXT("TitleBody", "타이틀 화면으로 돌아갈까요? 저장하지 않은 진행 상황은 사라집니다.");
		Descriptor.ConfirmText = LOCTEXT("TitleConfirm", "돌아가기");
	}
	Descriptor.CancelText = LOCTEXT("Cancel", "취소");
	PendingDialog->SetupDialog(Descriptor);
	PendingDialog->OnDialogClosed.AddUniqueDynamic(this, &ThisClass::HandleConfirmResult);
}

void UTerSystemMenuWidget::HandleConfirmResult(const ETerUIDialogResult Result)
{
	if (PendingDialog) { PendingDialog->OnDialogClosed.RemoveDynamic(this, &ThisClass::HandleConfirmResult); }
	PendingDialog = nullptr;
	const EPendingAction Action = PendingAction;
	PendingAction = EPendingAction::None;
	if (Result != ETerUIDialogResult::Confirmed) { return; }
	if (Action == EPendingAction::Quit)
	{
		UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
	}
	else if (Action == EPendingAction::ReturnToTitle)
	{
		const TSoftObjectPtr<UWorld> Map = TitleMap;
		if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer())) { PlayerController->ClosePauseMenu(); }
		UGameplayStatics::OpenLevelBySoftObjectPtr(this, Map);
	}
}

#undef LOCTEXT_NAMESPACE
