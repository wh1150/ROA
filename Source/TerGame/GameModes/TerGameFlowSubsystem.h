// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"

#include "TerGameFlowSubsystem.generated.h"

class UTerGamePhaseDefinition;
class UTerPhaseParticipantComponent;

UENUM(BlueprintType)
enum class ETerPhaseMatchType : uint8
{
	Exact,
	Partial
};

DECLARE_DELEGATE_TwoParams(FOnTerPhaseEvent, const FGameplayTag& /*OldPhase*/, const FGameplayTag& /*NewPhase*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnTerPhaseChanged, const FGameplayTag& /*OldPhase*/, const FGameplayTag& /*NewPhase*/);

/** Owns Ter phase transition rules and dispatches phase GAS grants to participants. */
UCLASS()
class TERGAME_API UTerGameFlowSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Ter|GameFlow")
	bool TryStartPhase(const FGameplayTag& NewPhaseTag);

	UFUNCTION(BlueprintPure, Category="Ter|GameFlow")
	bool IsPhaseActive(const FGameplayTag& PhaseTag) const;

	UFUNCTION(BlueprintPure, Category="Ter|GameFlow")
	FGameplayTag GetCurrentPhaseTag() const;

	void SetExperiencePhaseDefinitions(const TArray<TObjectPtr<UTerGamePhaseDefinition>>& InPhaseDefinitions);

	void RegisterParticipant(UTerPhaseParticipantComponent* Participant);
	void UnregisterParticipant(UTerPhaseParticipantComponent* Participant);

	int32 GetRegisteredParticipantCount() const;
	FString GetParticipantDebugSummary() const;

	FDelegateHandle WhenPhaseStartsOrIsActive(const FGameplayTag& PhaseTag, FOnTerPhaseEvent&& Delegate, ETerPhaseMatchType MatchType = ETerPhaseMatchType::Exact);
	FDelegateHandle WhenPhaseEnds(const FGameplayTag& PhaseTag, FOnTerPhaseEvent&& Delegate, ETerPhaseMatchType MatchType = ETerPhaseMatchType::Exact);
	void RemovePhaseObserver(FDelegateHandle Handle);

	FOnTerPhaseChanged& OnPhaseChanged() { return PhaseChangedEvent; }

	/** Called by ATerGameState on clients after CurrentPhaseTag replication. */
	void NotifyReplicatedPhaseChanged(const FGameplayTag& OldPhaseTag, const FGameplayTag& NewPhaseTag);

private:
	struct FTerPhaseObserver
	{
		FDelegateHandle Handle;
		FGameplayTag ObservedPhaseTag;
		ETerPhaseMatchType MatchType = ETerPhaseMatchType::Exact;
		bool bNotifyOnStart = false;
		bool bNotifyOnEnd = false;
		FOnTerPhaseEvent Delegate;
	};

	bool IsValidTransition(const FGameplayTag& OldPhaseTag, const FGameplayTag& NewPhaseTag) const;
	bool DoesPhaseMatch(const FGameplayTag& ObservedPhaseTag, const FGameplayTag& ActualPhaseTag, ETerPhaseMatchType MatchType) const;
	const UTerGamePhaseDefinition* FindPhaseDefinition(const FGameplayTag& PhaseTag) const;
	void BroadcastPhaseChanged(const FGameplayTag& OldPhaseTag, const FGameplayTag& NewPhaseTag);

	TMap<FGameplayTag, TObjectPtr<const UTerGamePhaseDefinition>> PhaseDefinitions;
	TArray<TWeakObjectPtr<UTerPhaseParticipantComponent>> Participants;
	TArray<FTerPhaseObserver> PhaseObservers;
	FOnTerPhaseChanged PhaseChangedEvent;
};
