// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Companion/TerCompanion.h"
#include "Companion/TerCompanionPeekCoverComponent.h"

#include "TerSuget.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class UTexture2D;
class UAnimSequence;

/** Visual situations are more detailed than the shared companion behavior tags. */
UENUM(BlueprintType)
enum class ETerSugetPresentationState : uint8
{
	Idle UMETA(DisplayName="평상시"),
	ApproachInterest UMETA(DisplayName="상자 발견 / 접근"),
	OrbitInterest UMETA(DisplayName="상자 주변 배회"),
	StartledByLeaderLeaving UMETA(DisplayName="플레이어 멀어짐 감지"),
	ReturnFromInterest UMETA(DisplayName="상자에서 플레이어에게 복귀"),
	EncounterStart UMETA(DisplayName="몬스터 조우 / 놀람"),
	MoveToCover UMETA(DisplayName="엄폐물로 도망"),
	PeekFromCover UMETA(DisplayName="엄폐 중 빼꼼"),
	ReturnFromCombat UMETA(DisplayName="전투 종료 후 복귀"),
};

USTRUCT(BlueprintType)
struct FTerSugetPresentation
{
	GENERATED_BODY()

	/** None leaves the mesh in its reference pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Presentation")
	TObjectPtr<UAnimSequence> Animation;

	/** Second animation in the playback order. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Presentation")
	TObjectPtr<UAnimSequence> AlternateAnimation;

	/** Third animation in the chest inspection order, after AlternateAnimation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Presentation")
	TObjectPtr<UAnimSequence> ThirdAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Presentation", meta=(ClampMin="1"))
	int32 Emotion = 1;
};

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
	virtual void OnConstruction(const FTransform& Transform) override;

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Visual")
	USkeletalMeshComponent* GetSugetMesh() const { return SugetMesh; }

	/** Apply editable appearance settings without modifying shared material assets. */
	UFUNCTION(BlueprintCallable, Category="Ter|Suget|Appearance")
	void ApplyAppearance();

	/** One-based demo indices. Suget's additional index 11 combines eyes 7 with mouth 2. */
	UFUNCTION(BlueprintCallable, Category="Ter|Suget|Appearance")
	void SetEmotionIndex(int32 NewEmotionIndex);

	UFUNCTION(BlueprintCallable, Category="Ter|Suget|Appearance")
	void SetMouthSpeaking(bool bNewMouthSpeaking);

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Presentation")
	ETerSugetPresentationState GetPresentationState() const { return PresentationState; }

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Suget|Presentation")
	void OnPresentationStateChanged(ETerSugetPresentationState NewState);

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
	/** Ongoing states loop; the two startled reactions play once before returning/fleeing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Presentation")
	TMap<ETerSugetPresentationState, FTerSugetPresentation> StatePresentations;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Visual")
	TObjectPtr<USkeletalMeshComponent> SugetMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Visual")
	TObjectPtr<UStaticMeshComponent> SugetEyes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Visual")
	TObjectPtr<UStaticMeshComponent> SugetMouth;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Visual")
	TObjectPtr<UStaticMeshComponent> SugetSpeech;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance")
	FLinearColor BodyColor = FLinearColor(0.940625f, 0.940625f, 0.940625f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance")
	FLinearColor DecalsColor = FLinearColor(0.050502f, 0.348183f, 0.794792f, 0.8f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance")
	FLinearColor GlowColor = FLinearColor(0.018764f, 0.582463f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance", meta=(ClampMin="0.0"))
	float EmissionPower = 23.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance", meta=(ClampMin="0.0", ClampMax="1.0"))
	float Metallic = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance", meta=(ClampMin="0.0", ClampMax="1.0"))
	float Roughness = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance")
	TObjectPtr<UTexture2D> Decals;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance")
	FVector2D DecalTiling = FVector2D(1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance", meta=(ClampMin="1"))
	int32 EmotionIndex = 1;

	/** Vertical UV offset for expression 9's eyes only. Positive values move the artwork down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance", meta=(ClampMin="-0.25", ClampMax="0.25"))
	float Emotion9EyeVerticalOffset = 0.04f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance", meta=(DisplayName="Mouth Speak"))
	bool bMouthSpeaking = false;

	virtual void BeginPlay() override;
	virtual void HandleActiveBehaviorChanged(const FTerCompanionBehaviorRequest& PreviousRequest,
		const FTerCompanionBehaviorRequest& NewRequest) override;
	virtual void HandleInterestSourceDetected(AActor* InterestActor, const FVector& InterestLocation) override;

private:
	void UpdateMeshVisibility();
	void UpdateStatePresentation();
	void SetPresentationState(ETerSugetPresentationState NewState);
	void PlayPresentationAnimation();
	UAnimSequence* GetInterestAnimation() const;
	bool IsGreetingPlayer() const;
	float GetReactionDuration(ETerSugetPresentationState State) const;

	void UpdateCurrentBehavior(float DeltaSeconds);
	void UpdateInvestigateBehavior();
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
	FRotator GetLeaderFacingRotation() const;
	FVector GetFollowLocation() const;
	FVector GetCurrentInterestLocation() const;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow")
	FVector FollowOffset = FVector(-170.0f, 110.0f, 120.0f);

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.0"))
	float FollowSpeed = 280.0f;

	/** Within this horizontal player distance, share their animated heading even while following. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Follow", meta=(ClampMin="0.0", Units="cm", AllowPrivateAccess="true"))
	float ShareLeaderFacingDistance = 400.0f;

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

	/** Maximum vertical offset above the chest's interest point; keeps the existing height as the ceiling. */
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest", meta=(Units="cm"))
	float InterestHeight = 80.0f;

	/** Minimum offset used when choosing the next inspection point. */
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest", meta=(Units="cm"))
	float InterestMinimumHeight = 0.0f;

	/** Fast movement between stationary chest inspection performances. */
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest", meta=(ClampMin="0.0"))
	float InterestRepositionSpeed = 900.0f;

	/** Angular spacing between successive inspection points around the chest. */
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest", meta=(ClampMin="1.0", ClampMax="90.0", Units="deg"))
	float InterestOrbitStepAngle = 60.0f;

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

	/** Kept under its original property name to preserve BP values; now a final correction range, not arrival tolerance. */
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Combat", meta=(ClampMin="0.01", DisplayName="Cover Final Approach Distance", Units="cm"))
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
	float CurrentInterestHeight = 0.0f;
	float CoverPeekSide = 0.0f;
	double NextIdleDialogueAt = 0.0;
	double NextCoverReevaluationAt = 0.0;
	bool bEncounterActive = false;
	bool bDistractionTimerActive = false;
	bool bUsingPeekCover = false;
	bool bOrbitingInterest = false;
	bool bMovingBetweenInterestPoints = false;
	bool bInterestActionStarted = false;
	int32 InterestAnimationIndex = 0;
	bool bReturningFromInterest = false;
	bool bReturningFromCombat = false;
	bool bPresentationInitialized = false;
	bool bPlayingAlternateAnimation = false;
	ETerSugetPresentationState PresentationState = ETerSugetPresentationState::Idle;
	double EncounterStartReactionUntil = 0.0;
	ETerCompanionService PendingService = ETerCompanionService::None;

	FTimerHandle DistractionTimerHandle;
	FTimerHandle StartledTimerHandle;
	FTimerHandle ServiceReactionTimerHandle;
	FTimerHandle EncounterRecoveryTimerHandle;
};
