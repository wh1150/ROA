// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/Phases/TerGamePhaseSubsystem.h"

#include "AbilitySystem/Phases/TerGamePhaseAbility.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameModes/TerGameState.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGamePhaseSubsystem)

bool UTerGamePhaseSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return Super::ShouldCreateSubsystem(Outer);
}

void UTerGamePhaseSubsystem::StartPhase(TSubclassOf<UTerGamePhaseAbility> PhaseAbility, FTerGamePhaseDelegate PhaseEndedCallback)
{
	UWorld* World = GetWorld();
	ATerGameState* GameState = World ? World->GetGameState<ATerGameState>() : nullptr;
	UTerAbilitySystemComponent* GameStateASC = GameState ? GameState->GetTerAbilitySystemComponent() : nullptr;
	if (!PhaseAbility || !GameState || !GameState->HasAuthority() || !GameStateASC)
	{
		PhaseEndedCallback.ExecuteIfBound(nullptr);
		return;
	}

	FGameplayAbilitySpec PhaseSpec(PhaseAbility, 1, INDEX_NONE, this);
	const FGameplayAbilitySpecHandle SpecHandle = GameStateASC->GiveAbilityAndActivateOnce(PhaseSpec);
	if (const FGameplayAbilitySpec* Spec = GameStateASC->FindAbilitySpecFromHandle(SpecHandle); Spec && Spec->IsActive())
	{
		ActivePhaseMap.FindOrAdd(SpecHandle).PhaseEndedCallback = MoveTemp(PhaseEndedCallback);
	}
	else
	{
		PhaseEndedCallback.ExecuteIfBound(nullptr);
	}
}

bool UTerGamePhaseSubsystem::StartPhaseByTag(const FGameplayTag& PhaseTag, FTerGamePhaseDelegate PhaseEndedCallback)
{
	if (const TSubclassOf<UTerGamePhaseAbility>* PhaseAbility = ExperiencePhaseAbilities.Find(PhaseTag))
	{
		StartPhase(*PhaseAbility, MoveTemp(PhaseEndedCallback));
		return true;
	}

	PhaseEndedCallback.ExecuteIfBound(nullptr);
	return false;
}

void UTerGamePhaseSubsystem::SetExperiencePhaseAbilities(const TArray<TSubclassOf<UTerGamePhaseAbility>>& InPhaseAbilities)
{
	ExperiencePhaseAbilities.Reset();
	for (const TSubclassOf<UTerGamePhaseAbility>& PhaseAbility : InPhaseAbilities)
	{
		const UTerGamePhaseAbility* PhaseCDO = PhaseAbility ? PhaseAbility->GetDefaultObject<UTerGamePhaseAbility>() : nullptr;
		if (PhaseCDO && PhaseCDO->GetGamePhaseTag().IsValid())
		{
			ExperiencePhaseAbilities.Add(PhaseCDO->GetGamePhaseTag(), PhaseAbility);
		}
	}
}

void UTerGamePhaseSubsystem::K2_StartPhase(TSubclassOf<UTerGamePhaseAbility> Phase, const FTerGamePhaseDynamicDelegate& PhaseEnded)
{
	const FTerGamePhaseDelegate EndedDelegate = FTerGamePhaseDelegate::CreateWeakLambda(const_cast<UObject*>(PhaseEnded.GetUObject()), [PhaseEnded](const UTerGamePhaseAbility* EndedPhase)
	{
		PhaseEnded.ExecuteIfBound(EndedPhase);
	});

	StartPhase(Phase, EndedDelegate);
}

void UTerGamePhaseSubsystem::WhenPhaseStartsOrIsActive(FGameplayTag PhaseTag, ETerGamePhaseTagMatchType MatchType, const FTerGamePhaseTagDelegate& WhenPhaseActive)
{
	FPhaseObserver& Observer = PhaseStartObservers.AddDefaulted_GetRef();
	Observer.PhaseTag = PhaseTag;
	Observer.MatchType = MatchType;
	Observer.PhaseCallback = WhenPhaseActive;

	for (const TPair<FGameplayAbilitySpecHandle, FTerGamePhaseEntry>& Pair : ActivePhaseMap)
	{
		if (Observer.IsMatch(Pair.Value.PhaseTag))
		{
			WhenPhaseActive.ExecuteIfBound(Pair.Value.PhaseTag);
			break;
		}
	}
}

void UTerGamePhaseSubsystem::WhenPhaseEnds(FGameplayTag PhaseTag, ETerGamePhaseTagMatchType MatchType, const FTerGamePhaseTagDelegate& WhenPhaseEnd)
{
	FPhaseObserver& Observer = PhaseEndObservers.AddDefaulted_GetRef();
	Observer.PhaseTag = PhaseTag;
	Observer.MatchType = MatchType;
	Observer.PhaseCallback = WhenPhaseEnd;
}

void UTerGamePhaseSubsystem::K2_WhenPhaseStartsOrIsActive(FGameplayTag PhaseTag, ETerGamePhaseTagMatchType MatchType, FTerGamePhaseTagDynamicDelegate WhenPhaseActive)
{
	WhenPhaseStartsOrIsActive(PhaseTag, MatchType, FTerGamePhaseTagDelegate::CreateWeakLambda(WhenPhaseActive.GetUObject(), [WhenPhaseActive](const FGameplayTag& ActivePhaseTag)
	{
		WhenPhaseActive.ExecuteIfBound(ActivePhaseTag);
	}));
}

void UTerGamePhaseSubsystem::K2_WhenPhaseEnds(FGameplayTag PhaseTag, ETerGamePhaseTagMatchType MatchType, FTerGamePhaseTagDynamicDelegate WhenPhaseEnd)
{
	WhenPhaseEnds(PhaseTag, MatchType, FTerGamePhaseTagDelegate::CreateWeakLambda(WhenPhaseEnd.GetUObject(), [WhenPhaseEnd](const FGameplayTag& EndedPhaseTag)
	{
		WhenPhaseEnd.ExecuteIfBound(EndedPhaseTag);
	}));
}

bool UTerGamePhaseSubsystem::IsPhaseActive(const FGameplayTag& PhaseTag) const
{
	for (const TPair<FGameplayAbilitySpecHandle, FTerGamePhaseEntry>& Pair : ActivePhaseMap)
	{
		if (Pair.Value.PhaseTag.MatchesTag(PhaseTag))
		{
			return true;
		}
	}

	return false;
}

void UTerGamePhaseSubsystem::NotifyReplicatedPhaseChanged(const FGameplayTag& OldPhaseTag, const FGameplayTag& NewPhaseTag)
{
	if (!GetWorld() || GetWorld()->GetNetMode() != NM_Client || OldPhaseTag == NewPhaseTag)
	{
		return;
	}

	if (OldPhaseTag.IsValid())
	{
		BroadcastPhaseEnded(OldPhaseTag);
	}
	if (NewPhaseTag.IsValid())
	{
		BroadcastPhaseStarted(NewPhaseTag);
	}
}

void UTerGamePhaseSubsystem::OnBeginPhase(const UTerGamePhaseAbility* PhaseAbility, const FGameplayAbilitySpecHandle PhaseAbilityHandle)
{
	if (!PhaseAbility)
	{
		return;
	}

	const FGameplayTag IncomingPhaseTag = PhaseAbility->GetGamePhaseTag();
	ATerGameState* GameState = GetWorld() ? GetWorld()->GetGameState<ATerGameState>() : nullptr;
	UTerAbilitySystemComponent* GameStateASC = GameState ? GameState->GetTerAbilitySystemComponent() : nullptr;
	if (!IncomingPhaseTag.IsValid() || !GameStateASC)
	{
		return;
	}

	TArray<FGameplayAbilitySpecHandle> HandlesToCancel;
	for (const TPair<FGameplayAbilitySpecHandle, FTerGamePhaseEntry>& Pair : ActivePhaseMap)
	{
		if (!IncomingPhaseTag.MatchesTag(Pair.Value.PhaseTag))
		{
			HandlesToCancel.Add(Pair.Key);
		}
	}

	for (const FGameplayAbilitySpecHandle HandleToCancel : HandlesToCancel)
	{
		GameStateASC->CancelAbilityHandle(HandleToCancel);
	}

	ActivePhaseMap.FindOrAdd(PhaseAbilityHandle).PhaseTag = IncomingPhaseTag;
	GameState->SetCurrentPhaseTag(IncomingPhaseTag);
	BroadcastPhaseStarted(IncomingPhaseTag);
	UE_LOG(LogTer, Log, TEXT("Beginning Ter phase '%s' (%s)"), *IncomingPhaseTag.ToString(), *GetNameSafe(PhaseAbility));
}

void UTerGamePhaseSubsystem::OnEndPhase(const UTerGamePhaseAbility* PhaseAbility, const FGameplayAbilitySpecHandle PhaseAbilityHandle)
{
	FTerGamePhaseEntry Entry;
	if (!ActivePhaseMap.RemoveAndCopyValue(PhaseAbilityHandle, Entry))
	{
		return;
	}

	Entry.PhaseEndedCallback.ExecuteIfBound(PhaseAbility);
	BroadcastPhaseEnded(Entry.PhaseTag);
	UpdateReplicatedPhaseTag();
	UE_LOG(LogTer, Log, TEXT("Ended Ter phase '%s' (%s)"), *Entry.PhaseTag.ToString(), *GetNameSafe(PhaseAbility));
}

bool UTerGamePhaseSubsystem::FPhaseObserver::IsMatch(const FGameplayTag& ComparePhaseTag) const
{
	return MatchType == ETerGamePhaseTagMatchType::ExactMatch
		? ComparePhaseTag == PhaseTag
		: ComparePhaseTag.MatchesTag(PhaseTag);
}

void UTerGamePhaseSubsystem::BroadcastPhaseStarted(const FGameplayTag& PhaseTag)
{
	for (const FPhaseObserver& Observer : PhaseStartObservers)
	{
		if (Observer.IsMatch(PhaseTag))
		{
			Observer.PhaseCallback.ExecuteIfBound(PhaseTag);
		}
	}
}

void UTerGamePhaseSubsystem::BroadcastPhaseEnded(const FGameplayTag& PhaseTag)
{
	for (const FPhaseObserver& Observer : PhaseEndObservers)
	{
		if (Observer.IsMatch(PhaseTag))
		{
			Observer.PhaseCallback.ExecuteIfBound(PhaseTag);
		}
	}
}

void UTerGamePhaseSubsystem::UpdateReplicatedPhaseTag()
{
	ATerGameState* GameState = GetWorld() ? GetWorld()->GetGameState<ATerGameState>() : nullptr;
	if (!GameState || !GameState->HasAuthority())
	{
		return;
	}

	FGameplayTag ReplacementTag;
	for (const TPair<FGameplayAbilitySpecHandle, FTerGamePhaseEntry>& Pair : ActivePhaseMap)
	{
		if (!ReplacementTag.IsValid() || Pair.Value.PhaseTag.MatchesTag(ReplacementTag))
		{
			ReplacementTag = Pair.Value.PhaseTag;
		}
	}

	GameState->SetCurrentPhaseTag(ReplacementTag);
}
