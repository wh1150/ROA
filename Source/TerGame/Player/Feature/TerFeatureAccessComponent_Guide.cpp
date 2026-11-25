#include "Player/Feature/TerFeatureAccessComponent.h"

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
#include "UI/Guide/TerUIGuideTextWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"
#include "Widgets/SViewport.h"

namespace TerFeatureAccessComponent_GuidePrivate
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
		FGuideConfirmInputProcessor(UTerFeatureAccessComponent* InAccess, ATerPlayerController* InController)
			: Access(InAccess), Controller(InController)
		{
		}

		bool HandleKeyDownEvent(FSlateApplication& Slate, const FKeyEvent& Event) override
		{
			UTerFeatureAccessComponent* FeatureAccess = Access.Get();
			ATerPlayerController* Player = Controller.Get();
			const FTerUIGuideStep* Step = FeatureAccess ? FeatureAccess->GetCurrentGuideStep() : nullptr;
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
				FeatureAccess->NotifyUIActionPerformed(TerPlayerTags::Input_UI_Confirm, NAME_None);
			}
			return true;
		}

		void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override
		{
		}

	private:
		TWeakObjectPtr<UTerFeatureAccessComponent> Access;
		TWeakObjectPtr<ATerPlayerController> Controller;
	};
}

bool UTerFeatureAccessComponent::StartGuide(FGuid OwnerId, FName GuideId, FTerUIGuideFinished OnFinished)
{
	if (bGuideEndingPlay || GuideRunId.IsValid() || !OwnerId.IsValid() || GuideId.IsNone())
	{
		return false;
	}

	ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	ATerPlayerController* Player = PlayerState ? Cast<ATerPlayerController>(PlayerState->GetPlayerController()) : nullptr;
	UGameInstance* GameInstance = Player ? Player->GetGameInstance() : nullptr;
	UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	const FTerUIGuideRow* Row = GuideTable ? GuideTable->FindRow<FTerUIGuideRow>(GuideId, TEXT("UI Guide"), false) : nullptr;
	if (!Player || !Player->IsLocalController() || !Player->HasAuthority() || Player->IsActorBeingDestroyed()
		|| Player->IsTransitionInputBlocked() || !Manager || !Row || Row->Steps.IsEmpty())
	{
		return false;
	}

	const FGuid RunId = FGuid::NewGuid();
	GuideRunId = RunId;
	GuideOwnerId = OwnerId;
	ActiveGuideId = GuideId;
	ActiveGuideRow = *Row;
	GuideController = Player;
	GuideFinished = MoveTemp(OnFinished);

	UTerUIActivatableWidget* Text = Manager->PushExtensionWidgetForPlayer(
		Player->GetLocalPlayer(), UITags::UI_Layer_GuideOverlay, UITags::UI_Extension_Guide_Text);
	if (GuideRunId != RunId)
	{
		if (GuideTextWidget.Get() != Text)
		{
			TerFeatureAccessComponent_GuidePrivate::RemoveGuideText(Manager, Text);
		}
		return false;
	}

	GuideTextWidget = Text;
	if (!Cast<UTerUIGuideTextWidget>(Text))
	{
		FinishGuide(true, false);
		return false;
	}

	const FGameplayTag Screen = ActiveGuideRow.Screen;
	if (Screen.IsValid() && !Player->TryOpenMenuScreen(Screen, ETerMenuOpenSource::Event))
	{
		if (GuideRunId == RunId)
		{
			FinishGuide(true, false);
		}
		return false;
	}
	if (GuideRunId != RunId)
	{
		return false;
	}
	if (!Player->AcquirePopupPause(RunId))
	{
		if (GuideRunId == RunId)
		{
			FinishGuide(true, false);
		}
		return false;
	}
	if (GuideRunId != RunId)
	{
		Player->ReleasePopupPause(RunId);
		return false;
	}

	GuideStepIndex = 0;
	if (FSlateApplication::IsInitialized())
	{
		GuideInputProcessor = MakeShared<TerFeatureAccessComponent_GuidePrivate::FGuideConfirmInputProcessor>(this, Player);
		FSlateApplication::Get().RegisterInputPreProcessor(GuideInputProcessor, EInputPreProcessorType::PreEngine);
	}
	BroadcastGuideChanged(GuideId, GuideStepIndex, false);
	return true;
}

void UTerFeatureAccessComponent::CancelGuide(FGuid OwnerId)
{
	if (GuideRunId.IsValid() && GuideOwnerId == OwnerId)
	{
		FinishGuide(true);
	}
}

bool UTerFeatureAccessComponent::IsGuideActive() const
{
	return GuideStepIndex != INDEX_NONE;
}

bool UTerFeatureAccessComponent::IsUIActionAllowed(FGameplayTag Action, FName TargetId) const
{
	return !IsGuideActive() || IsUIActionHighlighted(Action, TargetId);
}

bool UTerFeatureAccessComponent::IsUIActionHighlighted(FGameplayTag Action, FName TargetId) const
{
	using namespace TerFeatureAccessComponent_GuidePrivate;
	const FTerUIGuideStep* Step = GetCurrentGuideStep();
	return Step && (Matches(Step->CompleteOn, Action, TargetId) || Step->AlsoAllowed.ContainsByPredicate(
		[Action, TargetId](const FTerUIGuideAllowance& Allowance)
		{
			return Matches(Allowance, Action, TargetId);
		}));
}

bool UTerFeatureAccessComponent::CanCloseScreen() const
{
	return !IsGuideActive();
}

void UTerFeatureAccessComponent::NotifyUIActionPerformed(FGameplayTag Action, FName TargetId)
{
	const FTerUIGuideStep* Step = GetCurrentGuideStep();
	if (!Step)
	{
		return;
	}

	const bool bCompletesStep = Step->CompleteOn.Action.IsValid()
		? TerFeatureAccessComponent_GuidePrivate::Matches(Step->CompleteOn, Action, TargetId)
		: Action == TerPlayerTags::Input_UI_Confirm;
	if (!bCompletesStep)
	{
		return;
	}

	if (GuideStepIndex + 1 == ActiveGuideRow.Steps.Num())
	{
		FinishGuide(false);
		return;
	}

	++GuideStepIndex;
	BroadcastGuideChanged(ActiveGuideId, GuideStepIndex, false);
}

const FTerUIGuideStep* UTerFeatureAccessComponent::GetCurrentGuideStep() const
{
	return ActiveGuideRow.Steps.IsValidIndex(GuideStepIndex) ? &ActiveGuideRow.Steps[GuideStepIndex] : nullptr;
}

void UTerFeatureAccessComponent::BroadcastGuideChanged(FName GuideId, int32 StepIndex, bool bEnded) const
{
	if (GetWorld() && UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerUIGuideChangedMessage Message;
		Message.PlayerState = Cast<ATerPlayerState>(GetOwner());
		Message.GuideId = GuideId;
		Message.StepIndex = StepIndex;
		Message.bEnded = bEnded;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerMenuAccessTags::Message_UIGuideChanged, Message);
	}
}

void UTerFeatureAccessComponent::FinishGuide(bool bCancelled, bool bNotifyFinished)
{
	const FGuid RunId = GuideRunId;
	const FName GuideId = ActiveGuideId;
	const int32 LastStep = GuideStepIndex;
	const auto Text = GuideTextWidget;
	const auto Player = GuideController;
	const auto InputProcessor = MoveTemp(GuideInputProcessor);
	FTerUIGuideFinished OnFinished = MoveTemp(GuideFinished);

	GuideRunId.Invalidate();
	GuideOwnerId.Invalidate();
	ActiveGuideId = NAME_None;
	GuideStepIndex = INDEX_NONE;
	ActiveGuideRow = FTerUIGuideRow();
	GuideController.Reset();
	GuideTextWidget.Reset();
	GuideFinished.Unbind();

	if (InputProcessor && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	if (ATerPlayerController* Controller = Player.Get())
	{
		Controller->ReleasePopupPause(RunId);
	}
	if (Text.IsValid() && GuideTextWidget.Get() != Text.Get())
	{
		UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
		TerFeatureAccessComponent_GuidePrivate::RemoveGuideText(Manager, Text.Get());
	}
	if (LastStep != INDEX_NONE)
	{
		BroadcastGuideChanged(GuideId, LastStep, true);
	}
	if (bNotifyFinished)
	{
		OnFinished.ExecuteIfBound(bCancelled);
	}
}
