#include "UI/Viewmodel/TerObjectiveViewModel.h"

#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerTags.h"

bool UTerObjectiveViewModel::StartListening(APlayerController* PlayerController)
{
	StopListening();
	if (!IsValid(PlayerController) || !PlayerController->IsLocalController()
		|| !UGameplayMessageSubsystem::HasInstance(PlayerController))
	{
		return false;
	}
	Player = PlayerController;
	UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(PlayerController);
	ChangedListener = Messages.RegisterListener(TerPlayerTags::UI_Objective_Changed, this, &ThisClass::HandleChanged);
	FTerObjectiveRequestMessage Request;
	Request.PlayerController = PlayerController;
	Messages.BroadcastMessage(TerPlayerTags::UI_Objective_Request, Request);
	return true;
}

void UTerObjectiveViewModel::StopListening()
{
	ChangedListener.Unregister();
	Player.Reset();
	Objectives.Reset();
	Markers.Reset();
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Objectives);
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Markers);
}

void UTerObjectiveViewModel::BeginDestroy()
{
	// Destruction only releases state; bound widgets must not receive a field notification from a dying object.
	ChangedListener.Unregister();
	Player.Reset();
	Objectives.Reset();
	Markers.Reset();
	Super::BeginDestroy();
}

void UTerObjectiveViewModel::HandleChanged(FGameplayTag Channel, const FTerObjectiveChangedMessage& Message)
{
	if (!Player.IsValid() || Message.PlayerController != Player.Get()
		|| Message.PlayerController->GetWorld() != Player->GetWorld())
	{
		return;
	}
	const int32 Index = Objectives.IndexOfByPredicate([&Message](const FTerObjectiveChangedMessage& Existing)
	{
		return Existing.RequestId == Message.RequestId && Existing.Layer == Message.Layer
			&& Existing.SessionId == Message.SessionId && Existing.ObjectiveId == Message.ObjectiveId;
	});
	if (!Message.bVisible)
	{
		if (Index == INDEX_NONE)
		{
			return;
		}
		Objectives.RemoveAt(Index);
	}
	else if (Index == INDEX_NONE)
	{
		Objectives.Add(Message);
	}
	else
	{
		Objectives[Index] = Message;
	}
	Markers.Reset();
	for (const FTerObjectiveChangedMessage& Objective : Objectives)
	{
		Markers.Append(Objective.Markers);
	}
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Objectives);
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Markers);
}
