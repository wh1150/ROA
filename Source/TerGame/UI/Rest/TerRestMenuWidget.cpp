#include "UI/Rest/TerRestMenuWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Button.h"
#include "Components/DynamicEntryBox.h"
#include "Input/Events.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/Input/TerUIInput.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/Tutorial/TerTutorialTags.h"
#include "Player/Tutorial/TerUIGuideTypes.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerMenuTabWidget.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerRestMenuWidget)

UTerRestMenuWidget::UTerRestMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Menu;
	bIsBackHandler = true;
	SetIsFocusable(true);
}

void UTerRestMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// Rows are fixed per WBP (Entries is a class default), so they are built once.
	if (EntryBox)
	{
		EntryBox->Reset(true);
		EntryTabs.Reset(Entries.Num());
		for (const FTerRestMenuEntry& Entry : Entries)
		{
			UTerMenuTabWidget* Tab = EntryBox->CreateEntry<UTerMenuTabWidget>();
			if (Tab)
			{
				// Applied by the tab's NativePreConstruct (the main menu sets the same per button instance).
				Tab->LabelJustification = EntryLabelJustification;
				Tab->SetLabel(Entry.Label);
				// Entries can come back from the entry box pool; never stack a second binding.
				Tab->OnTabClicked().RemoveAll(this);
				Tab->OnTabClicked().AddUObject(this, &ThisClass::HandleEntryClicked);
			}
			EntryTabs.Add(Tab);
		}
	}
}

void UTerRestMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// The menu stack pools this widget: Construct/Destruct repeat, Initialized runs once.
	if (BackHint)
	{
		BackHint->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBackHintClicked);
	}
	if (MenuAppear)
	{
		PlayAnimation(MenuAppear);
	}
}

void UTerRestMenuWidget::NativeDestruct()
{
	GuideListener.Unregister();
	if (BackHint)
	{
		BackHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleBackHintClicked);
	}
	Super::NativeDestruct();
}

void UTerRestMenuWidget::NativeOnActivated()
{
	if (ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>())
	{
		Controller->HandleRestMenuActivated(this);
	}
	// Refresh before activation so the desired focus target is not taken from a pooled instance's old state.
	RefreshEntries();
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
		GuideListener = Messages.RegisterListener(
			TerTutorialTags::Message_UIGuideChanged, this, &ThisClass::HandleGuideChanged);
	}
}

void UTerRestMenuWidget::NativeOnDeactivated()
{
	FeatureAccessListener.Unregister();
	CombatStateListener.Unregister();
	GuideListener.Unregister();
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
	for (const UTerMenuTabWidget* Tab : EntryTabs)
	{
		UButton* Button = Tab ? Tab->GetButton() : nullptr;
		if (Button && Button->GetIsEnabled())
		{
			return Button;
		}
	}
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

void UTerRestMenuWidget::RefreshEntries()
{
	bool bFocusedRowDisabled = false;
	for (int32 Index = 0; Index < EntryTabs.Num(); ++Index)
	{
		UTerMenuTabWidget* Tab = EntryTabs[Index];
		UButton* Button = Tab ? Tab->GetButton() : nullptr;
		if (!Button)
		{
			continue;
		}
		const bool bEnabled = CanOpenRestMenuEntry(Entries[Index].Screen);
		bFocusedRowDisabled |= !bEnabled && (Button->HasAnyUserFocus() || Button->HasFocusedDescendants());
		Tab->SetTabEnabled(bEnabled);
	}

	// Keep pad focus on the menu when the focused row was just disabled.
	if (bFocusedRowDisabled)
	{
		if (UWidget* Target = GetDesiredFocusTarget())
		{
			Target->SetFocus();
		}
	}
	BP_RefreshEntries();
}

void UTerRestMenuWidget::HandleEntryClicked(UTerMenuTabWidget* Tab)
{
	const int32 Index = EntryTabs.IndexOfByKey(Tab);
	if (Index != INDEX_NONE && Entries.IsValidIndex(Index))
	{
		TryOpenRestMenuEntry(Entries[Index].Screen);
	}
}

void UTerRestMenuWidget::HandleBackHintClicked()
{
	NativeOnHandleBackAction();
}

void UTerRestMenuWidget::HandleGuideChanged(FGameplayTag, const FTerUIGuideChangedMessage& Message)
{
	if (Message.PlayerState == GetOwningPlayerState())
	{
		RefreshEntries();
	}
}

void UTerRestMenuWidget::HandleFeatureAccessChanged(FGameplayTag, const FTerFeatureAccessChangedMessage& Message)
{
	const APlayerController* Controller = GetOwningPlayer();
	if (IsActivated() && Controller && Message.PlayerState == Controller->GetPlayerState<ATerPlayerState>())
	{
		RefreshEntries();
	}
}

void UTerRestMenuWidget::HandleCombatStateChanged(FGameplayTag, const FTerCombatStateMessage& Message)
{
	const APawn* Pawn = GetOwningPlayerPawn();
	if (IsActivated() && Pawn && Message.Instigator == Pawn)
	{
		RefreshEntries();
	}
}
