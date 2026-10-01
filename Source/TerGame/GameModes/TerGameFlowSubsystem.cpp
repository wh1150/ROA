// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/TerGameFlowSubsystem.h"

#include "Engine/World.h"
#include "GameModes/TerGameFlowTags.h"
#include "GameModes/TerGamePhaseDefinition.h"
#include "GameModes/TerGameState.h"
#include "GameModes/TerPhaseParticipantComponent.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameFlowSubsystem)

bool UTerGameFlowSubsystem::TryStartPhase(const FGameplayTag& NewPhaseTag)
{
	if (!NewPhaseTag.IsValid() || !GetWorld() || GetWorld()->GetNetMode() == NM_Client)
	{
		return false;
	}

	ATerGameState* TerGameState = GetWorld()->GetGameState<ATerGameState>();
	if (!TerGameState || !TerGameState->HasAuthority())
	{
		return false;
	}

	const FGameplayTag OldPhaseTag = TerGameState->GetCurrentPhaseTag();
	if (OldPhaseTag == NewPhaseTag)
	{
		return false;
	}

	if (!IsValidTransition(OldPhaseTag, NewPhaseTag))
	{
		UE_LOG(LogTer, Warning, TEXT("Rejected Ter phase transition %s -> %s"), *OldPhaseTag.ToString(), *NewPhaseTag.ToString());
		return false;
	}

	const UTerGamePhaseDefinition* OldPhaseDefinition = FindPhaseDefinition(OldPhaseTag);
	const UTerGamePhaseDefinition* NewPhaseDefinition = FindPhaseDefinition(NewPhaseTag);

	for (const TWeakObjectPtr<UTerPhaseParticipantComponent>& Participant : Participants)
	{
		if (Participant.IsValid())
		{
			Participant->ClearActivePhaseDefinition(OldPhaseDefinition);
		}
	}

	TerGameState->SetCurrentPhaseTag(NewPhaseTag);

	for (const TWeakObjectPtr<UTerPhaseParticipantComponent>& Participant : Participants)
	{
		if (Participant.IsValid())
		{
			Participant->ApplyPhaseDefinition(NewPhaseDefinition);
		}
	}

	BroadcastPhaseChanged(OldPhaseTag, NewPhaseTag);
	return true;
}

bool UTerGameFlowSubsystem::IsPhaseActive(const FGameplayTag& PhaseTag) const
{
	return PhaseTag.IsValid() && GetCurrentPhaseTag() == PhaseTag;
}

FGameplayTag UTerGameFlowSubsystem::GetCurrentPhaseTag() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const ATerGameState* TerGameState = World->GetGameState<ATerGameState>())
		{
			return TerGameState->GetCurrentPhaseTag();
		}
	}

	return FGameplayTag();
}

void UTerGameFlowSubsystem::SetExperiencePhaseDefinitions(const TArray<TObjectPtr<UTerGamePhaseDefinition>>& InPhaseDefinitions)
{
	PhaseDefinitions.Reset();

	for (const TObjectPtr<UTerGamePhaseDefinition>& PhaseDefinition : InPhaseDefinitions)
	{
		if (PhaseDefinition && PhaseDefinition->PhaseTag.IsValid())
		{
			PhaseDefinitions.Add(PhaseDefinition->PhaseTag, PhaseDefinition);
		}
	}

	const UTerGamePhaseDefinition* CurrentPhaseDefinition = FindPhaseDefinition(GetCurrentPhaseTag());
	if (CurrentPhaseDefinition && GetWorld() && GetWorld()->GetNetMode() != NM_Client)
	{
		for (const TWeakObjectPtr<UTerPhaseParticipantComponent>& Participant : Participants)
		{
			if (Participant.IsValid())
			{
				Participant->ApplyPhaseDefinition(CurrentPhaseDefinition);
			}
		}
	}
}

void UTerGameFlowSubsystem::RegisterParticipant(UTerPhaseParticipantComponent* Participant)
{
	if (!Participant || !GetWorld() || GetWorld()->GetNetMode() == NM_Client)
	{
		return;
	}

	Participants.AddUnique(Participant);

	if (const UTerGamePhaseDefinition* CurrentPhaseDefinition = FindPhaseDefinition(GetCurrentPhaseTag()))
	{
		Participant->ApplyPhaseDefinition(CurrentPhaseDefinition);
	}
}

void UTerGameFlowSubsystem::UnregisterParticipant(UTerPhaseParticipantComponent* Participant)
{
	Participants.RemoveAll([Participant](const TWeakObjectPtr<UTerPhaseParticipantComponent>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == Participant;
	});
}


int32 UTerGameFlowSubsystem::GetRegisteredParticipantCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<UTerPhaseParticipantComponent>& Participant : Participants)
	{
		Count += Participant.IsValid() ? 1 : 0;
	}
	return Count;
}

FString UTerGameFlowSubsystem::GetParticipantDebugSummary() const
{
	FString Summary;
	int32 ValidParticipantCount = 0;

	for (const TWeakObjectPtr<UTerPhaseParticipantComponent>& Participant : Participants)
	{
		if (Participant.IsValid())
		{
			Summary += FString::Printf(TEXT("%s\\n"), *Participant->GetDebugSummary());
			++ValidParticipantCount;
		}
	}

	return ValidParticipantCount > 0 ? Summary : TEXT("No registered ASC participants.");
}

FDelegateHandle UTerGameFlowSubsystem::WhenPhaseStartsOrIsActive(const FGameplayTag& PhaseTag, FOnTerPhaseEvent&& Delegate, ETerPhaseMatchType MatchType)
{
	FTerPhaseObserver Observer;
	Observer.Handle = FDelegateHandle(FDelegateHandle::GenerateNewHandle);
	Observer.ObservedPhaseTag = PhaseTag;
	Observer.MatchType = MatchType;
	Observer.bNotifyOnStart = true;
	Observer.Delegate = MoveTemp(Delegate);

	const FDelegateHandle Handle = Observer.Handle;
	PhaseObservers.Add(MoveTemp(Observer));

	const FGameplayTag CurrentPhaseTag = GetCurrentPhaseTag();
	if (DoesPhaseMatch(PhaseTag, CurrentPhaseTag, MatchType))
	{
		PhaseObservers.Last().Delegate.ExecuteIfBound(FGameplayTag(), CurrentPhaseTag);
	}

	return Handle;
}

FDelegateHandle UTerGameFlowSubsystem::WhenPhaseEnds(const FGameplayTag& PhaseTag, FOnTerPhaseEvent&& Delegate, ETerPhaseMatchType MatchType)
{
	FTerPhaseObserver Observer;
	Observer.Handle = FDelegateHandle(FDelegateHandle::GenerateNewHandle);
	Observer.ObservedPhaseTag = PhaseTag;
	Observer.MatchType = MatchType;
	Observer.bNotifyOnEnd = true;
	Observer.Delegate = MoveTemp(Delegate);

	const FDelegateHandle Handle = Observer.Handle;
	PhaseObservers.Add(MoveTemp(Observer));
	return Handle;
}

void UTerGameFlowSubsystem::RemovePhaseObserver(FDelegateHandle Handle)
{
	PhaseObservers.RemoveAll([Handle](const FTerPhaseObserver& Observer)
	{
		return Observer.Handle == Handle;
	});
}

void UTerGameFlowSubsystem::NotifyReplicatedPhaseChanged(const FGameplayTag& OldPhaseTag, const FGameplayTag& NewPhaseTag)
{
	if (!GetWorld() || GetWorld()->GetNetMode() != NM_Client)
	{
		return;
	}

	BroadcastPhaseChanged(OldPhaseTag, NewPhaseTag);
}

bool UTerGameFlowSubsystem::IsValidTransition(const FGameplayTag& OldPhaseTag, const FGameplayTag& NewPhaseTag) const
{
	if (!OldPhaseTag.IsValid())
	{
		return NewPhaseTag == TerGameTags::GamePhase_Ter_WaitingForPlayers;
	}

	if (OldPhaseTag == TerGameTags::GamePhase_Ter_WaitingForPlayers)
	{
		return NewPhaseTag == TerGameTags::GamePhase_Ter_Ready;
	}

	if (OldPhaseTag == TerGameTags::GamePhase_Ter_Ready)
	{
		return NewPhaseTag == TerGameTags::GamePhase_Ter_InProgress;
	}

	if (OldPhaseTag == TerGameTags::GamePhase_Ter_InProgress)
	{
		return NewPhaseTag == TerGameTags::GamePhase_Ter_PostGame;
	}

	if (OldPhaseTag == TerGameTags::GamePhase_Ter_PostGame)
	{
		return NewPhaseTag == TerGameTags::GamePhase_Ter_Shutdown;
	}

	return false;
}

bool UTerGameFlowSubsystem::DoesPhaseMatch(const FGameplayTag& ObservedPhaseTag, const FGameplayTag& ActualPhaseTag, ETerPhaseMatchType MatchType) const
{
	if (!ObservedPhaseTag.IsValid() || !ActualPhaseTag.IsValid())
	{
		return false;
	}

	return MatchType == ETerPhaseMatchType::Exact
		? ObservedPhaseTag == ActualPhaseTag
		: ActualPhaseTag.MatchesTag(ObservedPhaseTag);
}

const UTerGamePhaseDefinition* UTerGameFlowSubsystem::FindPhaseDefinition(const FGameplayTag& PhaseTag) const
{
	if (const TObjectPtr<const UTerGamePhaseDefinition>* Found = PhaseDefinitions.Find(PhaseTag))
	{
		return Found->Get();
	}

	return nullptr;
}

void UTerGameFlowSubsystem::BroadcastPhaseChanged(const FGameplayTag& OldPhaseTag, const FGameplayTag& NewPhaseTag)
{
	PhaseChangedEvent.Broadcast(OldPhaseTag, NewPhaseTag);

	const TArray<FTerPhaseObserver> ObserversSnapshot = PhaseObservers;
	for (const FTerPhaseObserver& Observer : ObserversSnapshot)
	{
		const bool bStarted = Observer.bNotifyOnStart
			&& OldPhaseTag != NewPhaseTag
			&& DoesPhaseMatch(Observer.ObservedPhaseTag, NewPhaseTag, Observer.MatchType);
		const bool bEnded = Observer.bNotifyOnEnd
			&& OldPhaseTag != NewPhaseTag
			&& DoesPhaseMatch(Observer.ObservedPhaseTag, OldPhaseTag, Observer.MatchType)
			&& !DoesPhaseMatch(Observer.ObservedPhaseTag, NewPhaseTag, Observer.MatchType);

		if (bStarted || bEnded)
		{
			Observer.Delegate.ExecuteIfBound(OldPhaseTag, NewPhaseTag);
		}
	}
}
