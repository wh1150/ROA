#include "UI/FrontEnd/TerPauseMenuWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/Tutorial/TerTutorialComponent.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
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
	AppearanceExtensionTag = UITags::UI_Extension_Menu_Appearance;
	SetIsFocusable(true);
}

void UTerPauseMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (BackHint)
	{
		BackHint->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBackHintClicked);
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
#if UE_BUILD_SHIPPING
		AppearanceButton->GetButton()->SetIsEnabled(false);
#else
		AppearanceButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenAppearanceScreen);
#endif
	}
	if (BackHint) { BackHint->SetHint(ETerUIKeyHint::Back); BackHint->SetLabel(LOCTEXT("Close", "닫기")); }
	if (ConfirmHint) { ConfirmHint->SetLabel(LOCTEXT("Select", "선택")); }
}

void UTerPauseMenuWidget::NativeDestruct()
{
	FeatureAccessListener.Unregister();
	CombatStateListener.Unregister();

	if (BackHint)
	{
		BackHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleBackHintClicked);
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

void UTerPauseMenuWidget::NativeOnActivated()
{
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
		FeatureAccessListener = Messages.RegisterListener(
			TerMenuAccessTags::Message_FeatureAccessChanged, this, &ThisClass::HandleFeatureAccessChanged);
		CombatStateListener = Messages.RegisterListener(
			TerPlayerTags::Message_CombatState, this, &ThisClass::HandleCombatStateChanged);
	}

	RefreshMenuTabs();
	Super::NativeOnActivated();
}

void UTerPauseMenuWidget::NativeOnDeactivated()
{
	FeatureAccessListener.Unregister();
	CombatStateListener.Unregister();

	if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()))
	{
		PlayerController->CancelLeaveGame(SystemMenu);
	}
	Super::NativeOnDeactivated();
}

UWidget* UTerPauseMenuWidget::NativeGetDesiredFocusTarget() const
{
	UButton* InventoryTab = InventoryButton ? InventoryButton->GetButton() : nullptr;
	UButton* SystemTab = SystemButton ? SystemButton->GetButton() : nullptr;
	UButton* SkillTab = SkillButton ? SkillButton->GetButton() : nullptr;
	UButton* AppearanceTab = AppearanceButton ? AppearanceButton->GetButton() : nullptr;
	UWidget* FirstEnabled = nullptr;
	APlayerController* PlayerController = GetOwningPlayer();

	// CommonUI refocuses the desired target whenever the input method changes (mouse/keyboard/gamepad), a tick
	// after the click or press that changed it. Keeping the focused button stops that from moving focus off the
	// button being pressed, which cancelled mouse clicks and made gamepad A press Inventory.
	for (UButton* Button : {InventoryTab, SystemTab, SkillTab, AppearanceTab})
	{
		if (!Button || !Button->GetIsEnabled())
		{
			continue;
		}

		if (PlayerController && Button->HasUserFocus(PlayerController))
		{
			return Button;
		}

		if (!FirstEnabled)
		{
			FirstEnabled = Button;
		}
	}

	return FirstEnabled;
}

void UTerPauseMenuWidget::HandleFeatureAccessChanged(
	FGameplayTag Channel, const FTerFeatureAccessChangedMessage& Message)
{
	if (Message.PlayerState && Message.PlayerState.Get() == GetOwningPlayerState())
	{
		RefreshMenuTabs();
	}
}

void UTerPauseMenuWidget::HandleCombatStateChanged(FGameplayTag Channel, const FTerCombatStateMessage& Message)
{
	if (Message.Instigator && Message.Instigator.Get() == GetOwningPlayerPawn())
	{
		RefreshMenuTabs();
	}
}

void UTerPauseMenuWidget::RefreshMenuTabs()
{
	ATerPlayerController* PlayerController = GetOwningPlayer<ATerPlayerController>();
	if (!PlayerController)
	{
		return;
	}

	UButton* InventoryTab = InventoryButton ? InventoryButton->GetButton() : nullptr;
	UButton* SkillTab = SkillButton ? SkillButton->GetButton() : nullptr;
	bool bMoveFocus = false;

	if (InventoryTab)
	{
		const bool bCanOpen = PlayerController->CanOpenMenuScreen(
			TerMenuAccessTags::Screen_Inventory, ETerMenuOpenSource::PauseMenu);
		bMoveFocus |= !bCanOpen && InventoryTab->HasUserFocus(PlayerController);
		InventoryTab->SetIsEnabled(bCanOpen);
	}

	if (SkillTab)
	{
		const bool bCanOpen = PlayerController->CanOpenMenuScreen(
			TerMenuAccessTags::Screen_SkillTree, ETerMenuOpenSource::PauseMenu);
		bMoveFocus |= !bCanOpen && SkillTab->HasUserFocus(PlayerController);
		SkillTab->SetIsEnabled(bCanOpen);
	}

	// --- 비활성 사유는 표시하지 않는다(D9). 이전에 남은 문구만 비운다.
	if (StatusText)
	{
		StatusText->SetText(FText::GetEmpty());
	}

	if (bMoveFocus)
	{
		if (UWidget* FocusTarget = NativeGetDesiredFocusTarget())
		{
			FocusTarget->SetUserFocus(PlayerController);
		}
	}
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
		NativeOnHandleBackAction();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

bool UTerPauseMenuWidget::NativeOnHandleBackAction()
{
	const ATerPlayerState* PlayerState = GetOwningPlayerState<ATerPlayerState>();
	const UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr;
	if (Tutorial && !Tutorial->CanCloseScreen())
	{
		return true;
	}
	CloseMenu();
	return true;
}

void UTerPauseMenuWidget::HandleBackHintClicked()
{
	NativeOnHandleBackAction();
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
	OpenMenuScreen(TerMenuAccessTags::Screen_Inventory);
}

void UTerPauseMenuWidget::OpenSkillScreen()
{
	OpenMenuScreen(TerMenuAccessTags::Screen_SkillTree);
}

void UTerPauseMenuWidget::OpenAppearanceScreen()
{
#if !UE_BUILD_SHIPPING
	if (!IsActivated() || bClosing || SystemMenu)
	{
		return;
	}
	if (const ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()); PlayerController && PlayerController->IsLeaveGamePending())
	{
		return;
	}
	UTerUIManagerSubsystem* Manager = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>()
		: nullptr;
	if (!AppearanceExtensionTag.IsValid() || !Manager || !Manager->IsPolicyInitialized())
	{
		if (StatusText)
		{
			StatusText->SetText(LOCTEXT("NoAppearanceScreen", "외형 화면을 열 수 없습니다."));
		}
		return;
	}

	CloseMenu();
	Manager->PushExtensionWidgetForPlayer(GetOwningLocalPlayer(), UITags::UI_Layer_Menu, AppearanceExtensionTag);
#endif
}

void UTerPauseMenuWidget::OpenMenuScreen(FGameplayTag Screen)
{
	ATerPlayerController* PlayerController = GetOwningPlayer<ATerPlayerController>();
	if (!PlayerController || !IsActivated() || bClosing || SystemMenu)
	{
		return;
	}

	PlayerController->TryOpenMenuScreen(Screen, ETerMenuOpenSource::PauseMenu);
}

void UTerPauseMenuWidget::OpenSystemMenu()
{
	const ATerPlayerState* PlayerState = GetOwningPlayerState<ATerPlayerState>();
	const UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr;
	if (Tutorial && !Tutorial->CanCloseScreen())
	{
		return;
	}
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
