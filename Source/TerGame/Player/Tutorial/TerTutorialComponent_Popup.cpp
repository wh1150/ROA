#include "Player/Tutorial/TerTutorialComponent.h"

#include "Player/TerPlayerController.h"
#include "Player/TerPopupMessages.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"

void UTerTutorialComponent::ShowTutorialPopup(FGuid RunId, ATerPlayerController& Player)
{
	if (!UGameplayMessageSubsystem::HasInstance(this))
	{
		FinishTutorial(RunId, false);
		return;
	}

	const FGuid RequestId = FGuid::NewGuid();
	PopupRequestId = RequestId;
	bDispatchingPopup = true;

	FTerPopupPresentationMessage Message;
	Message.PlayerController = &Player;
	Message.SessionId = RunId;
	Message.RequestId = RequestId;
	Message.PopupId = ActiveTutorialRow.PopupId;
	Message.bVisible = true;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Popup_Presentation, Message);
	if (ActiveTutorialRunId != RunId || PopupRequestId != RequestId)
	{
		return;
	}

	bDispatchingPopup = false;
	if (!bPopupAcknowledged)
	{
		UE_LOG(LogTer, Verbose, TEXT("Tutorial popup '%s' was not acknowledged."), *Message.PopupId.ToString());
		FinishTutorial(RunId, false);
		return;
	}

	if (bPopupClosedDuringDispatch)
	{
		ClearTutorialPopup(RunId, false);
		ContinueTutorial(RunId);
		return;
	}

	if (!Player.AcquirePopupPause(RequestId))
	{
		FinishTutorial(RunId, false);
		return;
	}

	if (PopupRequestId != RequestId)
	{
		Player.ReleasePopupPause(RequestId);
	}
}

void UTerTutorialComponent::HandlePopupAcknowledged(FGameplayTag, const FTerPopupResponseMessage& Message)
{
	if (bDispatchingPopup && MatchesTutorialPopup(Message))
	{
		bPopupAcknowledged = true;
	}
}

void UTerTutorialComponent::HandlePopupClosed(FGameplayTag, const FTerPopupResponseMessage& Message)
{
	if (!MatchesTutorialPopup(Message))
	{
		return;
	}

	if (bDispatchingPopup)
	{
		bPopupClosedDuringDispatch = true;
		return;
	}

	ClearTutorialPopup(Message.SessionId, false);
	ContinueTutorial(Message.SessionId);
}

bool UTerTutorialComponent::MatchesTutorialPopup(const FTerPopupResponseMessage& Message) const
{
	return PopupRequestId.IsValid() && Message.RequestId == PopupRequestId
		&& Message.SessionId == ActiveTutorialRunId && Message.PlayerController.Get() == PlayerController.Get();
}

void UTerTutorialComponent::ClearTutorialPopup(FGuid RunId, bool bHide)
{
	if (!PopupRequestId.IsValid())
	{
		return;
	}

	const FGuid RequestId = PopupRequestId;
	PopupRequestId.Invalidate();
	bDispatchingPopup = false;
	bPopupAcknowledged = false;
	bPopupClosedDuringDispatch = false;

	const TWeakObjectPtr<ATerPlayerController> Player = PlayerController;
	if (bHide && Player.IsValid() && UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerPopupPresentationMessage Message;
		Message.PlayerController = Player.Get();
		Message.SessionId = RunId;
		Message.RequestId = RequestId;
		Message.PopupId = ActiveTutorialRow.PopupId;
		Message.bVisible = false;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Popup_Presentation, Message);
	}

	if (ATerPlayerController* Controller = Player.Get())
	{
		Controller->ReleasePopupPause(RequestId);
	}
}
