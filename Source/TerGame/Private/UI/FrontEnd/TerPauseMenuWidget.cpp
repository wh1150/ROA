#include "UI/FrontEnd/TerPauseMenuWidget.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerTags.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerSystemMenuWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPauseMenuWidget)

#define LOCTEXT_NAMESPACE "Ter.PauseMenu"

UTerPauseMenuWidget::UTerPauseMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Menu;
	SetIsFocusable(true);
}

void UTerPauseMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	InventoryButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenInventory);
	SystemButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenSystemMenu);
	if (BackHint) { BackHint->SetHint(ETerUIKeyHint::Back); BackHint->SetLabel(LOCTEXT("Close", "닫기")); }
	if (ConfirmHint) { ConfirmHint->SetHint(ETerUIKeyHint::Confirm); ConfirmHint->SetLabel(LOCTEXT("Select", "선택")); }
}

void UTerPauseMenuWidget::NativeDestruct()
{
	if (SystemMenu)
	{
		SystemMenu->OnClosed.RemoveDynamic(this, &ThisClass::HandleSystemMenuClosed);
		SystemMenu->CloseMenu();
		SystemMenu = nullptr;
	}
	Super::NativeDestruct();
}

UWidget* UTerPauseMenuWidget::NativeGetDesiredFocusTarget() const
{
	return SystemMenu ? static_cast<UWidget*>(SystemButton.Get()) : static_cast<UWidget*>(InventoryButton.Get());
}

FReply UTerPauseMenuWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right)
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
	if (bClosing) { return; }
	TGuardValue<bool> ClosingGuard(bClosing, true);
	if (SystemMenu)
	{
		SystemMenu->OnClosed.RemoveDynamic(this, &ThisClass::HandleSystemMenuClosed);
		SystemMenu->CloseMenu();
		SystemMenu = nullptr;
	}
	OnClosed.Broadcast();
	DeactivateWidget();
}

void UTerPauseMenuWidget::OpenInventory()
{
	APlayerController* PlayerController = GetOwningPlayer();
	APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
	UTerPlayerAbilitySystemComponent* AbilitySystem = Cast<UTerPlayerAbilitySystemComponent>(
		UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn));
	if (!AbilitySystem)
	{
		StatusText->SetText(LOCTEXT("NoInventory", "인벤토리를 열 수 없습니다."));
		return;
	}
	// Resume the game first, then send the same input tag as the inventory key (GA_UIOpen).
	CloseMenu();
	AbilitySystem->AbilityInputTagPressed(TerPlayerTags::Input_UI_Inventory);
	AbilitySystem->AbilityInputTagReleased(TerPlayerTags::Input_UI_Inventory);
}

void UTerPauseMenuWidget::OpenSystemMenu()
{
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
	SystemButton->SetUserFocus(GetOwningPlayer());
}

#undef LOCTEXT_NAMESPACE
