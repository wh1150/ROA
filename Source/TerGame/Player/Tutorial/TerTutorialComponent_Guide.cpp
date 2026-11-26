#include "Player/Tutorial/TerTutorialComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Input/CommonUIActionRouterBase.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/Input/TerUIInput.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/Tutorial/TerTutorialTags.h"
#include "Skill/TerSkillComponent.h"
#include "TerLogChannels.h"
#include "UI/Guide/TerUIGuideTextWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"
#include "Widgets/SViewport.h"

namespace TerTutorialComponent_GuidePrivate
{
	bool Matches(const FTerUIGuideAllowance& Allowance, FGameplayTag Action, FName TargetId)
	{
		return Action.IsValid() && Action == Allowance.Action
			&& (Allowance.TargetId.IsNone() || Allowance.TargetId == TargetId);
	}

	void RemoveGuideText(UTerUIManagerSubsystem* Manager, UTerUIActivatableWidget* Widget)
	{
		if (!IsValid(Widget))
		{
			return;
		}
		if (Manager)
		{
			Manager->ForgetExtensionWidget(Widget);
			Manager->UnregisterLayerWidget(Widget);
		}
		Widget->RemoveFromParent();
	}

	class FGuideConfirmInputProcessor : public IInputProcessor
	{
	public:
		FGuideConfirmInputProcessor(UTerTutorialComponent* InTutorial, ATerPlayerController* InController)
			: Tutorial(InTutorial), Controller(InController)
		{
		}

		bool HandleKeyDownEvent(FSlateApplication& Slate, const FKeyEvent& Event) override
		{
			UTerTutorialComponent* Component = Tutorial.Get();
			ATerPlayerController* Player = Controller.Get();
			const FTerUIGuideStep* Step = Component ? Component->GetCurrentGuideStep() : nullptr;
			const ULocalPlayer* LocalPlayer = Player ? Player->GetLocalPlayer() : nullptr;
			if (!Step || Step->CompleteOn.Action.IsValid() || !LocalPlayer || Player->IsTransitionInputBlocked()
				|| Slate.GetUserIndexForController(LocalPlayer->GetControllerId()) != Event.GetUserIndex()
				|| !TerUIInput::IsActionKey(LocalPlayer, TerPlayerTags::Input_UI_Confirm, Event.GetKey()))
			{
				return false;
			}

			const UGameViewportClient* Viewport = LocalPlayer->ViewportClient.Get();
			const TSharedPtr<SViewport> ViewportWidget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
			const TSharedPtr<SWidget> FocusedWidget = Slate.GetUserFocusedWidget(Event.GetUserIndex());
			if (!ViewportWidget || (!Slate.HasUserFocusedDescendants(ViewportWidget.ToSharedRef(), Event.GetUserIndex())
				&& FocusedWidget.Get() != ViewportWidget.Get()))
			{
				return false;
			}

			const auto* Router = LocalPlayer->GetSubsystem<UCommonUIActionRouterBase>();
			const UCommonActivatableWidget* Leaf = Router ? Router->GetLeafmostActivatableWidget() : nullptr;
			const UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
			const UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
			const auto* LeafScreen = Cast<UTerUIActivatableWidget>(Leaf);
			if (Leaf && (Leaf->IsModal() || (Manager && Manager->IsWidgetInLayerForPlayer(
				Player->GetLocalPlayer(), UITags::UI_Layer_Modal, LeafScreen))))
			{
				return false;
			}

			if (!Event.IsRepeat())
			{
				Component->NotifyUIActionPerformed(TerPlayerTags::Input_UI_Confirm, NAME_None);
			}
			return true;
		}

		void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override
		{
		}

	private:
		TWeakObjectPtr<UTerTutorialComponent> Tutorial;
		TWeakObjectPtr<ATerPlayerController> Controller;
	};
}

bool UTerTutorialComponent::StartGuide(
	FGuid RunId, FName GuideId, FGameplayTag OpenedScreen, FTerUIGuideFinished OnFinished)
{
	if (bGuideEndingPlay || GuideRunId.IsValid() || !RunId.IsValid() || ActiveTutorialRunId != RunId)
	{
		return false;
	}

	ATerPlayerController* Player = GetLocalAuthorityPlayer();
	UGameInstance* GameInstance = Player ? Player->GetGameInstance() : nullptr;
	UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	const FTerUIGuideRow* Row = GuideTable ? GuideTable->FindRow<FTerUIGuideRow>(GuideId, TEXT("UI Guide"), false) : nullptr;
	if (!Manager)
	{
		return false;
	}
	if (!Row || Row->Steps.IsEmpty())
	{
		UE_LOG(LogTer, Warning, TEXT("UI guide '%s' is missing or has no steps in '%s'."),
			*GuideId.ToString(), *GetNameSafe(GuideTable));
		return false;
	}

	const FGameplayTag Screen = Row->Screen;
	GuideRunId = RunId;
	ActiveGuideId = GuideId;
	ActiveGuideScreen = Screen.IsValid() ? Screen : OpenedScreen;
	ActiveGuideRow = *Row;
	GuideFinished = MoveTemp(OnFinished);

	UTerUIActivatableWidget* Text = Manager->PushExtensionWidgetForPlayer(
		Player->GetLocalPlayer(), UITags::UI_Layer_GuideOverlay, UITags::UI_Extension_Guide_Text);
	if (GuideRunId != RunId)
	{
		if (GuideTextWidget.Get() != Text)
		{
			TerTutorialComponent_GuidePrivate::RemoveGuideText(Manager, Text);
		}
		return false;
	}

	GuideTextWidget = Text;
	if (!Cast<UTerUIGuideTextWidget>(Text))
	{
		UE_LOG(LogTer, Warning, TEXT("UI guide '%s' could not attach its text widget. "
			"Check the Guide.Text extension and the root GuideOverlay attachment."),
			*GuideId.ToString());
		FinishGuide(false);
		return false;
	}

	// Reuse the runner's screen, including a RestMenu child still transitioning in.
	if (Screen.IsValid() && Screen != OpenedScreen)
	{
		FText BlockedReason;
		if (!TryOpenTutorialScreen(*Player, Screen, BlockedReason))
		{
			if (GuideRunId == RunId)
			{
				UE_LOG(LogTer, Warning, TEXT("UI guide '%s' could not open screen '%s': %s"),
					*GuideId.ToString(), *Screen.ToString(), *BlockedReason.ToString());
				FinishGuide(false);
			}
			return false;
		}
	}
	if (GuideRunId != RunId)
	{
		return false;
	}

	if (ActiveGuideScreen == TerMenuAccessTags::Screen_SkillTree)
	{
		UTerUIActivatableWidget* SkillScreen = Manager->FindActiveExtensionWidgetForPlayer(
			Player->GetLocalPlayer(), UITags::UI_Extension_Menu_Skill, true);
		if (!Manager->IsWidgetInLayerForPlayer(Player->GetLocalPlayer(), UITags::UI_Layer_Menu, SkillScreen))
		{
			UE_LOG(LogTer, Warning, TEXT("UI guide '%s' could not find SkillTree on the Menu layer."), *GuideId.ToString());
			FinishGuide(false);
			return false;
		}
		if (!SkillScreen->IsActivated())
		{
			PendingGuideScreen = SkillScreen;
			PendingGuideActivationHandle = SkillScreen->OnActivated().AddUObject(this, &ThisClass::ActivateGuide, RunId);
			return true;
		}
	}

	ActivateGuide(RunId);
	return true;
}

void UTerTutorialComponent::ActivateGuide(FGuid RunId)
{
	if (GuideRunId != RunId)
	{
		return;
	}

	ClearPendingGuideActivation();
	ATerPlayerController* Player = GetLocalAuthorityPlayer();
	if (!Player)
	{
		CancelGuide();
		return;
	}

	if (FSlateApplication::IsInitialized())
	{
		GuideInputProcessor = MakeShared<TerTutorialComponent_GuidePrivate::FGuideConfirmInputProcessor>(this, Player);
		FSlateApplication::Get().RegisterInputPreProcessor(GuideInputProcessor, EInputPreProcessorType::PreEngine);
	}

	AdvanceGuide();
}

void UTerTutorialComponent::ClearPendingGuideActivation()
{
	if (UTerUIActivatableWidget* Screen = PendingGuideScreen.Get())
	{
		Screen->OnActivated().Remove(PendingGuideActivationHandle);
	}

	PendingGuideActivationHandle.Reset();
	PendingGuideScreen.Reset();
}

void UTerTutorialComponent::CancelGuide()
{
	if (GuideRunId.IsValid())
	{
		FinishGuide();
	}
}

void UTerTutorialComponent::NotifyScreenClosed(FGameplayTag Screen)
{
	if (Screen.IsValid() && GuideRunId.IsValid() && ActiveGuideScreen == Screen)
	{
		CancelGuide();
	}
}

bool UTerTutorialComponent::IsGuideActive() const
{
	return GuideStepIndex != INDEX_NONE;
}

bool UTerTutorialComponent::IsUIActionAllowed(FGameplayTag Action, FName TargetId) const
{
	return !IsGuideActive() || IsUIActionHighlighted(Action, TargetId);
}

bool UTerTutorialComponent::IsUIActionHighlighted(FGameplayTag Action, FName TargetId) const
{
	const FTerUIGuideStep* Step = GetCurrentGuideStep();
	return Step && TerTutorialComponent_GuidePrivate::Matches(Step->CompleteOn, Action, TargetId);
}

bool UTerTutorialComponent::CanCloseScreen() const
{
	return !bWaitingForInventoryEntry && !IsGuideActive();
}

void UTerTutorialComponent::NotifyUIActionPerformed(FGameplayTag Action, FName TargetId)
{
	const FTerUIGuideStep* Step = GetCurrentGuideStep();
	if (!Step)
	{
		return;
	}

	const bool bCompletesStep = Step->CompleteOn.Action.IsValid()
		? TerTutorialComponent_GuidePrivate::Matches(Step->CompleteOn, Action, TargetId)
		: Action == TerPlayerTags::Input_UI_Confirm;
	if (!bCompletesStep)
	{
		return;
	}

	AdvanceGuide();
}

void UTerTutorialComponent::AdvanceGuide()
{
	const UTerSkillComponent* Skills = GetOwner()->FindComponentByClass<UTerSkillComponent>();
	int32 NextStep = GuideStepIndex + 1;
	for (; ActiveGuideRow.Steps.IsValidIndex(NextStep); ++NextStep)
	{
		const FTerUIGuideAllowance& CompleteOn = ActiveGuideRow.Steps[NextStep].CompleteOn;
		if (!Skills || CompleteOn.Action != TerMenuAccessTags::Action_SkillLearn || CompleteOn.TargetId.IsNone())
		{
			break;
		}

		const FGameplayTag SkillTag = FGameplayTag::RequestGameplayTag(CompleteOn.TargetId, false);
		if (!Skills->HasSkill(SkillTag))
		{
			break;
		}
	}

	if (!ActiveGuideRow.Steps.IsValidIndex(NextStep))
	{
		FinishGuide();
		return;
	}

	GuideStepIndex = NextStep;
	BroadcastGuideChanged(ActiveGuideId, GuideStepIndex, false);
}

const FTerUIGuideStep* UTerTutorialComponent::GetCurrentGuideStep() const
{
	return ActiveGuideRow.Steps.IsValidIndex(GuideStepIndex) ? &ActiveGuideRow.Steps[GuideStepIndex] : nullptr;
}

void UTerTutorialComponent::BroadcastGuideChanged(FName GuideId, int32 StepIndex, bool bEnded) const
{
	if (GetWorld() && UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerUIGuideChangedMessage Message;
		Message.PlayerState = Cast<ATerPlayerState>(GetOwner());
		Message.GuideId = GuideId;
		Message.StepIndex = StepIndex;
		Message.bEnded = bEnded;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerTutorialTags::Message_UIGuideChanged, Message);
	}
}

void UTerTutorialComponent::FinishGuide(bool bNotifyFinished)
{
	const FName GuideId = ActiveGuideId;
	const int32 LastStep = GuideStepIndex;
	const auto Text = GuideTextWidget;
	const auto InputProcessor = MoveTemp(GuideInputProcessor);
	FTerUIGuideFinished OnFinished = MoveTemp(GuideFinished);

	GuideRunId.Invalidate();
	ActiveGuideId = NAME_None;
	ActiveGuideScreen = FGameplayTag();
	GuideStepIndex = INDEX_NONE;
	ActiveGuideRow = FTerUIGuideRow();
	GuideTextWidget.Reset();
	GuideFinished.Unbind();
	ClearPendingGuideActivation();

	if (InputProcessor && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	if (Text.IsValid() && GuideTextWidget.Get() != Text.Get())
	{
		UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
		TerTutorialComponent_GuidePrivate::RemoveGuideText(Manager, Text.Get());
	}
	if (LastStep != INDEX_NONE)
	{
		BroadcastGuideChanged(GuideId, LastStep, true);
	}
	if (bNotifyFinished)
	{
		OnFinished.ExecuteIfBound();
	}
}
