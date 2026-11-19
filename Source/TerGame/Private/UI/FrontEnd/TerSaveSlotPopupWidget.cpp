#include "UI/FrontEnd/TerSaveSlotPopupWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ButtonSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Player/TerPlayerController.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveMessages.h"
#include "Save/TerSaveTags.h"
#include "UI/FrontEnd/TerConfirmDialogWidget.h"
#include "UI/Style/TerUISkinWidget.h"
#include "UI/Style/TerUIStyleSettings.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"

#include "Player/Input/TerUIInput.h"
#include "Player/TerPlayerTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSaveSlotPopupWidget)

#define LOCTEXT_NAMESPACE "Ter.SaveSlots"

namespace
{
	constexpr int32 ManualSlotCount = 10;

	FString FormatLocalTime(const FDateTime& Utc)
	{
		return (Utc + (FDateTime::Now() - FDateTime::UtcNow())).ToString(TEXT("%Y-%m-%d  %H:%M"));
	}
}

UTerSaveSlotButton::UTerSaveSlotButton(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InitIsFocusable(true);
	OnClicked.AddDynamic(this, &ThisClass::HandleClicked);
}

void UTerSaveSlotButton::HandleClicked()
{
	OnSlotClicked.Broadcast(SlotIndex);
}

UTerSaveSlotPopupWidget::UTerSaveSlotPopupWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Menu;
	SetIsFocusable(true);
}

void UTerSaveSlotPopupWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (BackHint)
	{
		BackHint->OnClicked.AddUniqueDynamic(this, &ThisClass::ClosePopup);
	}
	if (ConfirmHint)
	{
		ConfirmHint->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintConfirm);
	}
	if (BackHint) { BackHint->SetHint(ETerUIKeyHint::Back); BackHint->SetLabel(LOCTEXT("Back", "뒤로")); }
	if (ConfirmHint) { ConfirmHint->SetHint(ETerUIKeyHint::Confirm); ConfirmHint->SetLabel(LOCTEXT("Select", "선택")); }
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
		SaveListener = Messages.RegisterListener(TerSaveTags::Message_SaveCompleted, this, &ThisClass::HandleSaveMessage);
		LoadListener = Messages.RegisterListener(TerSaveTags::Message_LoadCompleted, this, &ThisClass::HandleSaveMessage);
	}
	RebuildSlots();
}

void UTerSaveSlotPopupWidget::NativeDestruct()
{
	if (BackHint)
	{
		BackHint->OnClicked.RemoveDynamic(this, &ThisClass::ClosePopup);
	}
	if (ConfirmHint)
	{
		ConfirmHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintConfirm);
	}
	SaveListener.Unregister();
	LoadListener.Unregister();
	if (PendingDialog)
	{
		PendingDialog->OnDialogClosed.RemoveDynamic(this, &ThisClass::HandleConfirmResult);
		PendingDialog->DeactivateWidget();
		PendingDialog = nullptr;
	}
	Super::NativeDestruct();
}

void UTerSaveSlotPopupWidget::SetupSlots(const bool bInSaveMode)
{
	bSaveMode = bInSaveMode;
	RebuildSlots();
	if (UWidget* FocusTarget = NativeGetDesiredFocusTarget()) { FocusTarget->SetUserFocus(GetOwningPlayer()); }
}

void UTerSaveSlotPopupWidget::RebuildSlots()
{
	if (!SlotList || !WidgetTree) { return; }
	PopupTitle->SetText(bSaveMode ? LOCTEXT("SaveTitle", "저장하기") : LOCTEXT("LoadTitle", "불러오기"));
	const UTerSaveGameSubsystem* SaveSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	SlotList->ClearChildren();
	SlotButtons.Reset();
	UTerUISkinStyle* OptionRowStyle = UTerUIStyleSettings::Get().OptionRowStyle.Get();
	for (int32 SlotIndex = 1; SlotIndex <= ManualSlotCount; ++SlotIndex)
	{
		FDateTime SavedAt;
		const bool bHasData = SaveSubsystem && SaveSubsystem->GetManualSlotTimestamp(SlotIndex, SavedAt);
		UTerSaveSlotButton* Button = WidgetTree->ConstructWidget<UTerSaveSlotButton>();
		Button->SlotIndex = SlotIndex;
		Button->OnSlotClicked.AddUniqueDynamic(this, &ThisClass::HandleSlotClicked);
		Button->SetIsEnabled(bSaveMode || bHasData);
		// Same list skin as the option rows and popup choices; empty slots in load mode are disabled (muted).
		UTerUIButtonSkin::Wrap(Button, OptionRowStyle,
			FText::Format(LOCTEXT("SlotLabel", "슬롯 {0}    {1}"), SlotIndex,
				bHasData ? FText::FromString(FormatLocalTime(SavedAt)) : LOCTEXT("EmptySlot", "비어 있음")));
		UVerticalBoxSlot* ButtonSlot = SlotList->AddChildToVerticalBox(Button);
		ButtonSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
		SlotButtons.Add(Button);
	}
	StatusText->SetText(SaveSubsystem ? FText() : LOCTEXT("NoSaveSubsystem", "저장 시스템을 찾을 수 없습니다."));
}

UWidget* UTerSaveSlotPopupWidget::NativeGetDesiredFocusTarget() const
{
	for (UTerSaveSlotButton* Button : SlotButtons)
	{
		if (Button && Button->GetIsEnabled()) { return Button; }
	}
	return nullptr;
}

void UTerSaveSlotPopupWidget::HandleSlotClicked(const int32 SlotIndex)
{
	RequestSlotAction(SlotIndex);
}

void UTerSaveSlotPopupWidget::RequestSlotAction(const int32 SlotIndex)
{
	const UTerSaveGameSubsystem* SaveSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	FDateTime SavedAt;
	const bool bHasData = SaveSubsystem && SaveSubsystem->GetManualSlotTimestamp(SlotIndex, SavedAt);
	// Saving to an empty slot needs no confirmation; overwriting and loading do.
	if (bSaveMode && !bHasData)
	{
		ExecuteSlotAction(SlotIndex);
		return;
	}
	UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!ConfirmDialogClass || !Manager)
	{
		ExecuteSlotAction(SlotIndex);
		return;
	}
	PendingDialog = Cast<UTerConfirmDialogWidget>(Manager->PushWidgetForPlayer(GetOwningLocalPlayer(), UITags::UI_Layer_Modal, ConfirmDialogClass));
	if (!PendingDialog)
	{
		ExecuteSlotAction(SlotIndex);
		return;
	}
	PendingSlotIndex = SlotIndex;
	FTerUIDialogDescriptor Descriptor;
	Descriptor.Header = bSaveMode ? LOCTEXT("OverwriteHeader", "덮어쓰기") : LOCTEXT("LoadHeader", "불러오기");
	Descriptor.Body = bSaveMode
		? FText::Format(LOCTEXT("OverwriteBody", "슬롯 {0}의 저장 데이터를 덮어쓸까요?"), SlotIndex)
		: FText::Format(LOCTEXT("LoadBody", "슬롯 {0}을(를) 불러올까요? 저장하지 않은 진행 상황은 사라집니다."), SlotIndex);
	Descriptor.ConfirmText = bSaveMode ? LOCTEXT("OverwriteConfirm", "덮어쓰기") : LOCTEXT("LoadConfirm", "불러오기");
	Descriptor.CancelText = LOCTEXT("Cancel", "취소");
	PendingDialog->SetupDialog(Descriptor);
	PendingDialog->OnDialogClosed.AddUniqueDynamic(this, &ThisClass::HandleConfirmResult);
}

void UTerSaveSlotPopupWidget::HandleConfirmResult(const ETerUIDialogResult Result)
{
	if (PendingDialog) { PendingDialog->OnDialogClosed.RemoveDynamic(this, &ThisClass::HandleConfirmResult); }
	PendingDialog = nullptr;
	const int32 SlotIndex = PendingSlotIndex;
	PendingSlotIndex = INDEX_NONE;
	if (Result == ETerUIDialogResult::Confirmed && SlotIndex != INDEX_NONE)
	{
		ExecuteSlotAction(SlotIndex);
	}
}

void UTerSaveSlotPopupWidget::ExecuteSlotAction(const int32 SlotIndex)
{
	UTerSaveGameSubsystem* SaveSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	if (!SaveSubsystem) { return; }
	if (bSaveMode)
	{
		StatusText->SetText(SaveSubsystem->RequestManualSaveToSlot(SlotIndex)
			? LOCTEXT("Saving", "저장 중...") : LOCTEXT("SaveRejected", "지금은 저장할 수 없습니다."));
		return;
	}
	if (!SaveSubsystem->LoadSaveSlot(SlotIndex))
	{
		StatusText->SetText(LOCTEXT("LoadFailed", "이 슬롯을 불러오지 못했습니다."));
		return;
	}
	// The controller retains pause while closing the menu and waiting for the load and loading screen.
	if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()))
	{
		PlayerController->WatchRuntimeLoad(SlotIndex, GetClass());
		PlayerController->ClosePauseMenu();
	}
}

void UTerSaveSlotPopupWidget::ShowLoadFailure(const int32 SlotIndex)
{
	SetupSlots(false);
	StatusText->SetText(LOCTEXT("LoadFailed", "이 슬롯을 불러오지 못했습니다."));
	if (SlotButtons.IsValidIndex(SlotIndex - 1) && SlotButtons[SlotIndex - 1]->GetIsEnabled())
	{
		SlotButtons[SlotIndex - 1]->SetUserFocus(GetOwningPlayer());
	}
}

void UTerSaveSlotPopupWidget::HandleSaveMessage(FGameplayTag, const FTerSaveOperationCompletedMessage& Message)
{
	if (Message.Operation == ETerSaveOperation::Save)
	{
		StatusText->SetText(Message.Result == ETerSaveOperationResult::Success
			? FText::Format(LOCTEXT("SaveDone", "슬롯 {0}에 저장했습니다."), Message.SlotIndex)
			: LOCTEXT("SaveFailed", "저장에 실패했습니다."));
		const int32 FocusedSlot = Message.SlotIndex;
		RebuildSlots();
		if (SlotButtons.IsValidIndex(FocusedSlot - 1)) { SlotButtons[FocusedSlot - 1]->SetUserFocus(GetOwningPlayer()); }
	}
}

FReply UTerSaveSlotPopupWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Back, Key))
	{
		ClosePopup();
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

bool UTerSaveSlotPopupWidget::NativeOnHandleBackAction()
{
	ClosePopup();
	return true;
}

void UTerSaveSlotPopupWidget::ClosePopup()
{
	if (PendingDialog)
	{
		PendingDialog->OnDialogClosed.RemoveDynamic(this, &ThisClass::HandleConfirmResult);
		PendingDialog->DeactivateWidget();
		PendingDialog = nullptr;
	}
	DeactivateWidget();
	OnClosed.Broadcast();
}

// --- 키 안내 클릭은 현재 선택된 메뉴 버튼의 동작을 실행한다.
void UTerSaveSlotPopupWidget::HandleKeyHintConfirm()
{
	if (!IsActivated() || PendingDialog)
	{
		return;
	}
	for (UTerSaveSlotButton* Button : SlotButtons)
	{
		if (Button && Button->GetIsEnabled() && Button->HasUserFocus(GetOwningPlayer()))
		{
			Button->OnClicked.Broadcast();
			return;
		}
	}
}

#undef LOCTEXT_NAMESPACE
