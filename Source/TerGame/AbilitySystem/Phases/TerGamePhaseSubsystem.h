// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"

#include "TerGamePhaseSubsystem.generated.h"

class UTerGamePhaseAbility;

DECLARE_DYNAMIC_DELEGATE_OneParam(FTerGamePhaseDynamicDelegate, const UTerGamePhaseAbility*, Phase);
DECLARE_DELEGATE_OneParam(FTerGamePhaseDelegate, const UTerGamePhaseAbility* Phase);
DECLARE_DYNAMIC_DELEGATE_OneParam(FTerGamePhaseTagDynamicDelegate, const FGameplayTag&, PhaseTag);
DECLARE_DELEGATE_OneParam(FTerGamePhaseTagDelegate, const FGameplayTag& PhaseTag);

UENUM(BlueprintType)
enum class ETerGamePhaseTagMatchType : uint8
{
	ExactMatch,
	PartialMatch
};

/** Manages nested game phases as abilities running on the GameState ASC. */
UCLASS()
class TERGAME_API UTerGamePhaseSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	void StartPhase(TSubclassOf<UTerGamePhaseAbility> PhaseAbility, FTerGamePhaseDelegate PhaseEndedCallback = FTerGamePhaseDelegate());
	bool StartPhaseByTag(const FGameplayTag& PhaseTag, FTerGamePhaseDelegate PhaseEndedCallback = FTerGamePhaseDelegate());
	void SetExperiencePhaseAbilities(const TArray<TSubclassOf<UTerGamePhaseAbility>>& InPhaseAbilities);
	void WhenPhaseStartsOrIsActive(FGameplayTag PhaseTag, ETerGamePhaseTagMatchType MatchType, const FTerGamePhaseTagDelegate& WhenPhaseActive);
	void WhenPhaseEnds(FGameplayTag PhaseTag, ETerGamePhaseTagMatchType MatchType, const FTerGamePhaseTagDelegate& WhenPhaseEnd);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Ter|Game Phase", meta = (DisplayName = "Start Phase", AutoCreateRefTerm = "PhaseEnded"))
	void K2_StartPhase(TSubclassOf<UTerGamePhaseAbility> Phase, const FTerGamePhaseDynamicDelegate& PhaseEnded);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Ter|Game Phase", meta = (DisplayName = "When Phase Starts or Is Active", AutoCreateRefTerm = "WhenPhaseActive"))
	void K2_WhenPhaseStartsOrIsActive(FGameplayTag PhaseTag, ETerGamePhaseTagMatchType MatchType, FTerGamePhaseTagDynamicDelegate WhenPhaseActive);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Ter|Game Phase", meta = (DisplayName = "When Phase Ends", AutoCreateRefTerm = "WhenPhaseEnd"))
	void K2_WhenPhaseEnds(FGameplayTag PhaseTag, ETerGamePhaseTagMatchType MatchType, FTerGamePhaseTagDynamicDelegate WhenPhaseEnd);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, BlueprintPure = false, Category = "Ter|Game Phase")
	bool IsPhaseActive(const FGameplayTag& PhaseTag) const;

	/** Delivers replicated phase changes to client-side observers. */
	void NotifyReplicatedPhaseChanged(const FGameplayTag& OldPhaseTag, const FGameplayTag& NewPhaseTag);

	void OnBeginPhase(const UTerGamePhaseAbility* PhaseAbility, const FGameplayAbilitySpecHandle PhaseAbilityHandle);
	void OnEndPhase(const UTerGamePhaseAbility* PhaseAbility, const FGameplayAbilitySpecHandle PhaseAbilityHandle);

private:
	struct FTerGamePhaseEntry
	{
		FGameplayTag PhaseTag;
		FTerGamePhaseDelegate PhaseEndedCallback;
	};

	struct FPhaseObserver
	{
		bool IsMatch(const FGameplayTag& ComparePhaseTag) const;

		FGameplayTag PhaseTag;
		ETerGamePhaseTagMatchType MatchType = ETerGamePhaseTagMatchType::ExactMatch;
		FTerGamePhaseTagDelegate PhaseCallback;
	};

	void BroadcastPhaseStarted(const FGameplayTag& PhaseTag);
	void BroadcastPhaseEnded(const FGameplayTag& PhaseTag);
	void UpdateReplicatedPhaseTag();

	TMap<FGameplayAbilitySpecHandle, FTerGamePhaseEntry> ActivePhaseMap;
	TMap<FGameplayTag, TSubclassOf<UTerGamePhaseAbility>> ExperiencePhaseAbilities;
	TArray<FPhaseObserver> PhaseStartObservers;
	TArray<FPhaseObserver> PhaseEndObservers;
};
