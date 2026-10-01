// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Companion/TerCompanion.h"
#include "Companion/TerCompanionPeekCoverComponent.h"

#include "TerSuget.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerSugetServiceResponse, ETerCompanionService, Service,
	ETerCompanionServiceResponse, Response);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerSugetDialogueRequested, const FText&, Dialogue);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerSugetReaction);

/** First companion: cowardly, slow, easily distracted, and late to notice the player leaving. */
UCLASS(Blueprintable)
class TERGAME_API ATerSuget : public ATerCompanion
{
	GENERATED_BODY()

public:
	ATerSuget(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void Tick(float DeltaSeconds) override;

	/** Explicit hook for an interaction system that does not use TerCompanionInterestSource overlaps. */
	UFUNCTION(BlueprintCallable, Category="Ter|Suget")
	void NoticeInteractable(AActor* Interactable, FVector InterestLocation);

	/** Optional explicit destination; otherwise search for nearby cover with a view of the player. */
	UFUNCTION(BlueprintCallable, Category="Ter|Suget")
	void NotifyEncounterStarted(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation);

	UFUNCTION(BlueprintCallable, Category="Ter|Suget")
	void NotifyEncounterEnded();

	/** Actor-scoped threat registration used when several prototype monsters overlap at once. */
	UFUNCTION(BlueprintCallable, Category="Ter|Suget")
	void RegisterThreat(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation);

	UFUNCTION(BlueprintCallable, Category="Ter|Suget")
	void UnregisterThreat(AActor* ThreatActor);

	UFUNCTION(BlueprintCallable, Category="Ter|Suget")
	ETerCompanionServiceResponse RequestService(ETerCompanionService Service);

	UFUNCTION(BlueprintPure, Category="Ter|Suget")
	bool IsFrightened() const { return bEncounterActive; }

	UPROPERTY(BlueprintAssignable, Category="Ter|Suget")
	FTerSugetServiceResponse OnServiceResponse;

	UPROPERTY(BlueprintAssignable, Category="Ter|Suget")
	FTerSugetDialogueRequested OnIdleDialogueRequested;

	UPROPERTY(BlueprintAssignable, Category="Ter|Suget")
	FTerSugetReaction OnStartled;

protected:
	virtual void BeginPlay() override;
	virtual void HandleActiveBehaviorChanged(const FTerCompanionBehaviorRequest& PreviousRequest,
		const FTerCompanionBehaviorRequest& NewRequest) override;
	virtual void HandleInterestSourceDetected(AActor* InterestActor, const FVector& InterestLocation) override;

private:
	void UpdateCurrentBehavior(float DeltaSeconds);
	void UpdateInvestigateBehavior(float DeltaSeconds);
	void UpdateIdleDialogue();
	void StartDelayedInterestBreak();
	void RealizeLeaderIsGone();
	void FinishStartledReaction();
	void BeginServiceReturn();
	void FinishEncounterRecovery();
	void BeginFrightenedResponse(AActor* ThreatActor, const FVector& SuggestedHideLocation, bool bHasSuggestedHideLocation);
	void SelectFrightenedDestination(AActor* ThreatActor, const FVector& SuggestedHideLocation,
		bool bHasSuggestedHideLocation);
	void UpdateFrightenedCover();
	TArray<AActor*> GetActiveThreatActors() const;
	void UpdateCoverPresentation(float DeltaSeconds, bool bShouldPeek);
	FVector GetFollowLocation() const;
	FVector GetCurrentInterestLocation() const;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow")
	FVector FollowOffset = FVector(-170.0f, 110.0f, 120.0f);

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.0"))
	float FollowSpeed = 280.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.0"))
	float CatchUpSpeed = 520.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.0"))
	float CatchUpDistance = 700.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.0"))
	float ResumeFollowDistance = 260.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest", meta=(ClampMin="0.0"))
	float InvestigateSpeed = 220.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest", meta=(ClampMin="0.0"))
	float InterestOrbitRadius = 120.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest")
	float InterestHeight = 80.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest")
	float InterestOrbitDegreesPerSecond = 35.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest", meta=(ClampMin="0.0"))
	float InterestAbandonDistance = 850.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest")
	FVector2D DistractionDelayRange = FVector2D(1.0f, 2.0f);

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest", meta=(ClampMin="0.0"))
	float StartledDuration = 0.7f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Combat", meta=(ClampMin="0.0"))
	float FrightenedSpeed = 430.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Combat", meta=(ClampMin="0.0"))
	float FallbackFleeDistance = 1200.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Combat", meta=(ClampMin="0.0"))
	float MaximumFallbackFleeDistance = 1500.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Combat", meta=(ClampMin="0.0"))
	float CoverReevaluationInterval = 1.0f;

	/** An invalid view or exposed body must persist this long before replacing the cover. */
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Combat", meta=(ClampMin="0.0"))
	float CoverInvalidGracePeriod = 1.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Combat", meta=(ClampMin="1.0"))
	float CoverArrivalRadius = 5.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Debug", meta=(DisplayName="엄폐 디버그 표시"))
	bool bShowCoverDebug = false;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Combat", meta=(ClampMin="0.0"))
	float EncounterRecoveryDelay = 1.25f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Combat", meta=(ClampMin="0.0", ClampMax="80.0"))
	float SidePeekLeanAngle = 52.5f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Combat", meta=(ClampMin="0.0"))
	float PeekRotationInterpSpeed = 6.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Service", meta=(ClampMin="0.0"))
	float ServiceUseDistance = 250.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Service", meta=(ClampMin="0.0"))
	float ServiceReactionDelay = 0.8f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Dialogue")
	FVector2D IdleDialogueDelayRange = FVector2D(12.0f, 24.0f);

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Dialogue")
	TArray<FText> IdleDialogueLines;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerCompanionPeekCoverComponent> PeekCoverFinder;

	UPROPERTY()
	TObjectPtr<AActor> InterestTarget;

	UPROPERTY()
	TObjectPtr<AActor> CurrentThreat;

	UPROPERTY()
	TSet<TObjectPtr<AActor>> ActiveThreats;

	FVector CachedInterestLocation = FVector::ZeroVector;
	FVector HideLocation = FVector::ZeroVector;
	UPROPERTY()
	FTerCompanionPeekCoverResult ActiveCover;
	int32 CoverWaypointIndex = 0;
	FString CoverValidationStatus = TEXT("NO COVER");
	double CoverInvalidSince = -1.0;
	FRotator DefaultVisualRelativeRotation = FRotator::ZeroRotator;
	float InterestOrbitAngle = 0.0f;
	float CoverPeekSide = 0.0f;
	double NextIdleDialogueAt = 0.0;
	double NextCoverReevaluationAt = 0.0;
	bool bEncounterActive = false;
	bool bDistractionTimerActive = false;
	bool bUsingPeekCover = false;
	ETerCompanionService PendingService = ETerCompanionService::None;

	FTimerHandle DistractionTimerHandle;
	FTimerHandle StartledTimerHandle;
	FTimerHandle ServiceReactionTimerHandle;
	FTimerHandle EncounterRecoveryTimerHandle;
};
