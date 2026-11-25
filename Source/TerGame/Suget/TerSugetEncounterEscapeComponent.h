// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Suget/TerCompanionPeekCoverComponent.h"
#include "TerSugetEncounterEscapeComponent.generated.h"

UCLASS()
class TERGAME_API UTerSugetEncounterEscapeComponent : public UTerCompanionPeekCoverComponent
{
	GENERATED_BODY()

private:
	friend class ATerSuget;

	// --- 몬스터 조우 및 엄폐 이동 -----------------------------
	void RegisterThreat(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation);
	void UnregisterThreat(AActor* ThreatActor);
	void NotifyEncounterEnded();
	void SetLeaderCombat(bool bInCombat);
	void UpdateLeaderOpponents(const TArray<TObjectPtr<AActor>>& Opponents);
	void ScheduleEncounterRecovery();
	void UpdateFrightenedBehavior();
	void SelectFrightenedDestination(AActor* ThreatActor, const FVector& SuggestedHideLocation, bool bHasSuggestedHideLocation);
	void UpdateFrightenedCover();
	TArray<AActor*> GetActiveThreatActors() const;
	bool HasThreats() const { return bLeaderInCombat || !ActiveThreats.IsEmpty(); }
	AActor* FindClosestThreat(const FVector& Location) const;
	void ResetCoverValidation();
	void RequestCoverReevaluation();

	UPROPERTY()
	TSet<TObjectPtr<AActor>> ActiveThreats;

	UPROPERTY(Transient)
	TSet<TObjectPtr<AActor>> LeaderOpponents;

	double NextCoverReevaluationAt = 0.0;
	bool bCoverRequestIsValidation = false;
	bool bLeaderInCombat = false;
};
