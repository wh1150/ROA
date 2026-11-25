#include "UI/Rest/TerRestMenuWidget.h"

#include "Input/Events.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/Input/TerUIInput.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerRestMenuWidget)

UTerRestMenuWidget::UTerRestMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Menu;
	bIsBackHandler = true;
	SetIsFocusable(true);
}

void UTerRestMenuWidget::NativeOnActivated()
{
	if (ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>())
	{
		Controller->HandleRestMenuActivated(this);
	}
	Super::NativeOnActivated();
	if (!IsActivated())
	{
		return;
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
		FeatureAccessListener = Messages.RegisterListener(
			TerMenuAccessTags::Message_FeatureAccessChanged, this, &ThisClass::HandleFeatureAccessChanged);
		CombatStateListener = Messages.RegisterListener(
			TerPlayerTags::Message_CombatState, this, &ThisClass::HandleCombatStateChanged);
	}

	BP_RefreshEntries();
}

void UTerRestMenuWidget::NativeOnDeactivated()
{
	FeatureAccessListener.Unregister();
	CombatStateListener.Unregister();
	Super::NativeOnDeactivated();
}

bool UTerRestMenuWidget::NativeOnHandleBackAction()
{
	if (ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>())
	{
		Controller->HandleRestMenuBack();
	}
	return true;
}

FReply UTerRestMenuWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Back, Key)
		|| TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Menu, Key))
	{
		if (!Event.IsRepeat())
		{
			NativeOnHandleBackAction();
		}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

UWidget* UTerRestMenuWidget::NativeGetDesiredFocusTarget() const
{
	if (UWidget* Target = Super::NativeGetDesiredFocusTarget())
	{
		return Target;
	}
	return const_cast<UTerRestMenuWidget*>(this);
}

bool UTerRestMenuWidget::CanOpenRestMenuEntry(FGameplayTag Screen) const
{
	const ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>();
	return Controller && Controller->CanOpenMenuScreen(Screen, ETerMenuOpenSource::RestMenu);
}

bool UTerRestMenuWidget::TryOpenRestMenuEntry(FGameplayTag Screen)
{
	ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>();
	return Controller && Controller->TryOpenMenuScreen(Screen, ETerMenuOpenSource::RestMenu);
}

void UTerRestMenuWidget::HandleFeatureAccessChanged(FGameplayTag, const FTerFeatureAccessChangedMessage& Message)
{
	const APlayerController* Controller = GetOwningPlayer();
	if (IsActivated() && Controller && Message.PlayerState == Controller->GetPlayerState<ATerPlayerState>())
	{
		BP_RefreshEntries();
	}
}

void UTerRestMenuWidget::HandleCombatStateChanged(FGameplayTag, const FTerCombatStateMessage& Message)
{
	const APawn* Pawn = GetOwningPlayerPawn();
	if (IsActivated() && Pawn && Message.Instigator == Pawn)
	{
		BP_RefreshEntries();
	}
}
