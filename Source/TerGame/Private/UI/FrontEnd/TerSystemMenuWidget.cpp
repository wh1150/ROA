#include "UI/FrontEnd/TerSystemMenuWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerTags.h"
#include "UI/FrontEnd/TerConfirmDialogWidget.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerMenuTabWidget.h"
#include "UI/FrontEnd/TerMainMenuWidget.h"
#include "UI/FrontEnd/TerSaveSlotPopupWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"

#include "Player/Input/TerUIInput.h"
#include "Player/TerPlayerTags.h"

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
	if (BackHint)
	{
		BackHint->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseMenu);
	}
	if (ConfirmHint)
	{
		ConfirmHint->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintConfirm);
	}
	LeaveGameStateListener.Unregister();
	LeaveGameStateListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
		TerPlayerTags::Message_LeaveGame_StateChanged, this, &ThisClass::HandleLeaveGameStateChanged);
	SaveButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenSave);
	LoadButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenLoad);
	OptionsButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenOptions);
	TitleButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::ReturnToTitle);
	QuitButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::QuitGame);
	if (BackHint) { BackHint->SetHint(ETerUIKeyHint::Back); BackHint->SetLabel(LOCTEXT("Back", "뒤로")); }
	if (ConfirmHint) { ConfirmHint->SetHint(ETerUIKeyHint::Confirm); ConfirmHint->SetLabel(LOCTEXT("Select", "선택")); }
	RefreshLeaveGameState();
}

void UTerSystemMenuWidget::NativeDestruct()
{
	if (BackHint)
	{
		BackHint->OnClicked.RemoveDynamic(this, &ThisClass::CloseMenu);
	}
	if (ConfirmHint)
	{
		ConfirmHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintConfirm);
	}
	if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()))
	{
		PlayerController->CancelLeaveGame(this);
	}
	LeaveGameStateListener.Unregister();
	CloseChildren();
	Super::NativeDestruct();
}

void UTerSystemMenuWidget::NativeOnDeactivated()
{
	if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()))
	{
		PlayerController->CancelLeaveGame(this);
	}
	CloseChildren();
	Super::NativeOnDeactivated();
}

bool UTerSystemMenuWidget::IsWaitingToLeaveGame() const
{
	const ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer());
	return PlayerController && PlayerController->IsLeaveGamePending();
}

void UTerSystemMenuWidget::HandleLeaveGameStateChanged(FGameplayTag Channel, const FTerLeaveGameStateMessage& Message)
{
	if (Message.PlayerController == GetOwningPlayer())
	{
		RefreshLeaveGameState();
	}
}

void UTerSystemMenuWidget::RefreshLeaveGameState()
{
	const ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer());
	const ETerLeaveGameState State = PlayerController ? PlayerController->GetLeaveGameState() : ETerLeaveGameState::Idle;
	const bool bEnabled = State == ETerLeaveGameState::Idle;
	for (UButton* Button : {SaveButton->GetButton(), LoadButton->GetButton(), OptionsButton->GetButton(), TitleButton->GetButton(), QuitButton->GetButton()})
	{
		if (Button)
		{
			Button->SetIsEnabled(bEnabled);
		}
	}
	if (StatusText)
	{
		StatusText->SetText(State == ETerLeaveGameState::Saving ? LOCTEXT("SavingBeforeLeaving", "저장 중…")
			: State == ETerLeaveGameState::SaveFailed ? LOCTEXT("SaveBeforeLeavingFailed", "저장하지 못했습니다.") : FText::GetEmpty());
	}
	if (bEnabled && IsActivated())
	{
		if (UWidget* FocusTarget = NativeGetDesiredFocusTarget())
		{
			FocusTarget->SetUserFocus(GetOwningPlayer());
		}
	}
}

UWidget* UTerSystemMenuWidget::NativeGetDesiredFocusTarget() const
{
	// Keep the focused button when CommonUI refocuses on an input method change (see UTerPauseMenuWidget).
	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		for (UButton* Button : {SaveButton->GetButton(), LoadButton->GetButton(), OptionsButton->GetButton(), TitleButton->GetButton(), QuitButton->GetButton()})
		{
			if (Button && Button->HasUserFocus(PlayerController)) { return Button; }
		}
	}
	return LastFocusedButton.IsValid() ? LastFocusedButton.Get() : SaveButton->GetButton();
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
	if (IsWaitingToLeaveGame())
	{
		return FReply::Handled();
	}
	const FKey Key = Event.GetKey();
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Back, Key))
	{
		CloseMenu();
		return FReply::Handled();
	}
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Menu, Key))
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
	if (IsWaitingToLeaveGame())
	{
		return;
	}
	CloseChildren();
	DeactivateWidget();
	OnClosed.Broadcast();
}

void UTerSystemMenuWidget::OpenOptions()
{
	if (IsWaitingToLeaveGame())
	{
		return;
	}
	UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!SettingsWidgetClass || SettingsPanel || !Manager) { return; }
	LastFocusedButton = OptionsButton->GetButton();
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
	if (IsWaitingToLeaveGame())
	{
		return;
	}
	UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!SaveSlotPopupClass || SlotPopup || !Manager) { return; }
	LastFocusedButton = bSaveMode ? SaveButton->GetButton() : LoadButton->GetButton();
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
	if (IsWaitingToLeaveGame())
	{
		return;
	}
	const ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer());
	const bool bShouldSave = bSaveBeforeLeaving && PlayerController && PlayerController->SupportsSaveBeforeLeaving();
	UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (PendingDialog || !Manager || !ConfirmDialogClass) { return; }
	LastFocusedButton = Action == EPendingAction::Quit ? QuitButton->GetButton() : TitleButton->GetButton();
	PendingDialog = Cast<UTerConfirmDialogWidget>(Manager->PushWidgetForPlayer(GetOwningLocalPlayer(), UITags::UI_Layer_Modal, ConfirmDialogClass));
	if (!PendingDialog) { return; }
	PendingAction = Action;
	FTerUIDialogDescriptor Descriptor;
	if (Action == EPendingAction::Quit)
	{
		Descriptor.Header = LOCTEXT("QuitHeader", "게임 종료");
		Descriptor.Body = bShouldSave ? LOCTEXT("SaveAndQuitBody", "현재 진행 상황을 저장한 뒤 게임을 종료할까요?")
			: LOCTEXT("QuitWithoutSaveBody", "저장하지 않고 게임을 종료할까요?");
		Descriptor.ConfirmText = bShouldSave ? LOCTEXT("SaveAndQuitConfirm", "저장 후 종료") : LOCTEXT("QuitConfirm", "종료");
	}
	else
	{
		Descriptor.Header = LOCTEXT("TitleHeader", "타이틀로 돌아가기");
		Descriptor.Body = bShouldSave ? LOCTEXT("SaveAndTitleBody", "현재 진행 상황을 저장한 뒤 타이틀로 돌아갈까요?")
			: LOCTEXT("TitleWithoutSaveBody", "저장하지 않고 타이틀로 돌아갈까요?");
		Descriptor.ConfirmText = bShouldSave ? LOCTEXT("SaveAndTitleConfirm", "저장 후 타이틀로") : LOCTEXT("TitleConfirm", "돌아가기");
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
	if (Result != ETerUIDialogResult::Confirmed || Action == EPendingAction::None)
	{
		return;
	}
	ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer());
	if (!PlayerController || !PlayerController->RequestLeaveGame(
		Action == EPendingAction::Quit ? ETerLeaveGameAction::Quit : ETerLeaveGameAction::ReturnToTitle,
		bSaveBeforeLeaving, this, ConfirmDialogClass, TitleMap))
	{
		StatusText->SetText(LOCTEXT("LeaveGameUnavailable", "종료 요청을 시작할 수 없습니다. 잠시 후 다시 시도해 주세요."));
	}
}

// --- 키 안내 클릭은 현재 선택된 메뉴 버튼의 동작을 실행한다.
void UTerSystemMenuWidget::HandleKeyHintConfirm()
{
	if (!IsActivated() || IsWaitingToLeaveGame() || SettingsPanel || SlotPopup || PendingDialog)
	{
		return;
	}
	if (UButton* Button = Cast<UButton>(NativeGetDesiredFocusTarget()); Button && Button->GetIsEnabled())
	{
		Button->OnClicked.Broadcast();
	}
}

#undef LOCTEXT_NAMESPACE
