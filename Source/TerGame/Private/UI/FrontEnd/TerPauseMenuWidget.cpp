#include "UI/FrontEnd/TerPauseMenuWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerController.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerMenuTabWidget.h"
#include "UI/FrontEnd/TerSystemMenuWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"

#include "Player/Input/TerUIInput.h"
#include "Player/TerPlayerTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPauseMenuWidget)

#define LOCTEXT_NAMESPACE "Ter.PauseMenu"

UTerPauseMenuWidget::UTerPauseMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Menu;
	SkillExtensionTag = UITags::UI_Extension_Menu_Skill;
	AppearanceExtensionTag = UITags::UI_Extension_Menu_Appearance;
	SetIsFocusable(true);
}

void UTerPauseMenuWidget::NativeConstruct()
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
	InventoryButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenInventory);
	SystemButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenSystemMenu);
	if (SkillButton && SkillButton->GetButton())
	{
		SkillButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenSkillScreen);
	}
	if (AppearanceButton && AppearanceButton->GetButton())
	{
		AppearanceButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenAppearanceScreen);
	}
	if (BackHint) { BackHint->SetHint(ETerUIKeyHint::Back); BackHint->SetLabel(LOCTEXT("Close", "닫기")); }
	if (ConfirmHint) { ConfirmHint->SetLabel(LOCTEXT("Select", "선택")); }
}

void UTerPauseMenuWidget::NativeDestruct()
{
	if (BackHint)
	{
		BackHint->OnClicked.RemoveDynamic(this, &ThisClass::CloseMenu);
	}
	if (ConfirmHint)
	{
		ConfirmHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintConfirm);
	}
	if (SystemMenu)
	{
		if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()))
		{
			PlayerController->CancelLeaveGame(SystemMenu);
		}
		SystemMenu->OnClosed.RemoveDynamic(this, &ThisClass::HandleSystemMenuClosed);
		SystemMenu->CloseMenu();
		SystemMenu = nullptr;
	}
	if (GetGameInstance())
	{
		if (UTerUIManagerSubsystem* Manager = GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>())
		{
			Manager->ForgetExtensionWidget(this);
		}
	}
	Super::NativeDestruct();
}

void UTerPauseMenuWidget::NativeOnDeactivated()
{
	if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()))
	{
		PlayerController->CancelLeaveGame(SystemMenu);
	}
	Super::NativeOnDeactivated();
}

UWidget* UTerPauseMenuWidget::NativeGetDesiredFocusTarget() const
{
	// CommonUI refocuses the desired target whenever the input method changes (mouse/keyboard/gamepad), a tick
	// after the click or press that changed it. Keeping the focused button stops that from moving focus off the
	// button being pressed, which cancelled mouse clicks and made gamepad A press Inventory.
	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		for (UButton* Button : {InventoryButton->GetButton(), SystemButton->GetButton(), SkillButton ? SkillButton->GetButton() : nullptr,
			AppearanceButton ? AppearanceButton->GetButton() : nullptr})
		{
			if (Button && Button->HasUserFocus(PlayerController)) { return Button; }
		}
	}
	return SystemMenu ? static_cast<UWidget*>(SystemButton->GetButton()) : static_cast<UWidget*>(InventoryButton->GetButton());
}

FReply UTerPauseMenuWidget::NativeOnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event)
{
	// A click on the panel background (or CommonUI's fallback) focuses this widget itself, where
	// arrow keys/D-pad and Enter reach no button. Hand focus back to a button. This takes priority over
	// the designer Desired Focus Widget, which cannot follow the dynamic target.
	if (UWidget* FocusTarget = NativeGetDesiredFocusTarget())
	{
		FocusTarget->SetUserFocus(GetOwningPlayer());
		return FReply::Handled();
	}
	return Super::NativeOnFocusReceived(Geometry, Event);
}

FReply UTerPauseMenuWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Back, Key) || TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Menu, Key))
	{
		CloseMenu();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

bool UTerPauseMenuWidget::NativeOnHandleBackAction()
{
	CloseMenu();
	return true;
}

void UTerPauseMenuWidget::CloseMenu()
{
	if (const ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()); PlayerController && PlayerController->IsLeaveGamePending())
	{
		return;
	}
	if (bClosing) { return; }
	TGuardValue<bool> ClosingGuard(bClosing, true);
	if (SystemMenu)
	{
		SystemMenu->OnClosed.RemoveDynamic(this, &ThisClass::HandleSystemMenuClosed);
		SystemMenu->CloseMenu();
		SystemMenu = nullptr;
	}
	if (UTerUIManagerSubsystem* Manager = GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>())
	{
		Manager->ForgetExtensionWidget(this);
	}
	OnClosed.Broadcast();
	DeactivateWidget();
}

void UTerPauseMenuWidget::OpenInventory()
{
	if (const ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()); PlayerController && PlayerController->IsLeaveGamePending())
	{
		return;
	}
	UTerUIManagerSubsystem* Manager = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>()
		: nullptr;
	if (!InventoryExtensionTag.IsValid() || !Manager || !Manager->IsPolicyInitialized())
	{
		StatusText->SetText(LOCTEXT("NoInventory", "인벤토리를 열 수 없습니다."));
		return;
	}

	// 닫힘 알림에서 컨트롤러가 Menu 레이어를 정리하므로 인벤토리는 그 이후에 연다.
	CloseMenu();
	Manager->PushExtensionWidgetForPlayer(
		GetOwningLocalPlayer(), UITags::UI_Layer_Menu, InventoryExtensionTag);
}

void UTerPauseMenuWidget::OpenSkillScreen()
{
	if (const ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()); PlayerController && PlayerController->IsLeaveGamePending())
	{
		return;
	}
	UTerUIManagerSubsystem* Manager = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>()
		: nullptr;
	if (!SkillExtensionTag.IsValid() || !Manager || !Manager->IsPolicyInitialized())
	{
		StatusText->SetText(LOCTEXT("NoSkillScreen", "스킬 화면을 열 수 없습니다."));
		return;
	}

	// --- 인벤토리와 같은 순서: 메뉴를 닫아 Menu 레이어를 정리한 뒤 Extension 데이터의 스킬 화면을 연다.
	CloseMenu();
	Manager->PushExtensionWidgetForPlayer(GetOwningLocalPlayer(), UITags::UI_Layer_Menu, SkillExtensionTag);
}

void UTerPauseMenuWidget::OpenAppearanceScreen()
{
	if (const ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()); PlayerController && PlayerController->IsLeaveGamePending())
	{
		return;
	}
	UTerUIManagerSubsystem* Manager = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>()
		: nullptr;
	if (!AppearanceExtensionTag.IsValid() || !Manager || !Manager->IsPolicyInitialized())
	{
		StatusText->SetText(LOCTEXT("NoAppearanceScreen", "외형 화면을 열 수 없습니다."));
		return;
	}

	// --- 인벤토리·스킬과 같은 순서: 메뉴를 닫아 Menu 레이어를 정리한 뒤 Extension 데이터의 외형 화면을 연다.
	CloseMenu();
	Manager->PushExtensionWidgetForPlayer(GetOwningLocalPlayer(), UITags::UI_Layer_Menu, AppearanceExtensionTag);
}

void UTerPauseMenuWidget::OpenSystemMenu()
{
	if (const ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()); PlayerController && PlayerController->IsLeaveGamePending())
	{
		return;
	}
	if (!SystemMenuClass || SystemMenu) { return; }
	UTerUIManagerSubsystem* Manager = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>()
		: nullptr;
	if (!Manager || !Manager->IsPolicyInitialized())
	{
		StatusText->SetText(LOCTEXT("NoUIPolicy", "UI가 준비되지 않았습니다."));
		return;
	}
	SystemMenu = Cast<UTerSystemMenuWidget>(
		Manager->PushWidgetForPlayer(GetOwningLocalPlayer(), UITags::UI_Layer_Menu, SystemMenuClass));
	if (SystemMenu)
	{
		SystemMenu->OnClosed.AddUniqueDynamic(this, &ThisClass::HandleSystemMenuClosed);
	}
}

void UTerPauseMenuWidget::HandleSystemMenuClosed()
{
	if (SystemMenu)
	{
		SystemMenu->OnClosed.RemoveDynamic(this, &ThisClass::HandleSystemMenuClosed);
	}
	SystemMenu = nullptr;
	SystemButton->GetButton()->SetUserFocus(GetOwningPlayer());
}

// --- 키 안내 클릭은 현재 선택된 메뉴 버튼의 동작을 실행한다.
void UTerPauseMenuWidget::HandleKeyHintConfirm()
{
	if (!IsActivated() || SystemMenu)
	{
		return;
	}
	if (UButton* Button = Cast<UButton>(NativeGetDesiredFocusTarget()); Button && Button->GetIsEnabled())
	{
		Button->OnClicked.Broadcast();
	}
}

#undef LOCTEXT_NAMESPACE
