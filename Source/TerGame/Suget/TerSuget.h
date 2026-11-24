// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Suget/TerCompanion.h"
#include "Suget/TerCompanionPeekCoverComponent.h"
#include "Combat/Damage/TerDamageable.h"
#include "GameFramework/GameplayMessageSubsystem.h"

#include "TerSuget.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class UMaterialBillboardComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture2D;
class UAnimSequence;
class UTerScanComponent;
class ATerPlayerController;
class UTerSugetStateTreeComponent;
class UTerSugetPaintComponent;
struct FTerBossEncounterMessage;

UENUM(BlueprintType)
enum class ETerSugetPingRouteStatus : uint8
{
	None,
	Pending,
	Ready,
	Failed,
};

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

	// --- BP: Face 라이브러리 Expressions의 이름. None이면 현재 표정을 유지한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Presentation")
	FName ExpressionName = NAME_None;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerSugetServiceResponse, ETerCompanionService, Service,
	ETerCompanionServiceResponse, Response);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerSugetDialogueRequested, const FText&, Dialogue);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerSugetReaction);

UENUM(BlueprintType)
enum class ETerSugetIdlePlay : uint8
{
	None,
	BodyBump,
	CirclePlayer,
	FacePester
};

UENUM()
enum class ETerSugetIdleStage : uint8
{
	HomeApproach, InitialWatch, LeftApproach, LeftWatch, TiltWatch,
	RightApproach, RightWatch, LeftReturn, LeftReturnWatch, Charge, Retreat,
	DazedWatch, AngryWatch, AfterDoubleWatch, Bounce,
	Leave, AwayWait, GlanceTurn, GlanceHold, ReturnFront, FinalAngryWatch, FinalDazedWatch, SadWatch,
	GroundApproach, GroundPlay, ReturnHome
};

/** First companion: cowardly, slow, easily distracted, and late to notice the player leaving. */
UCLASS(Blueprintable)
class TERGAME_API ATerSuget : public ATerCompanion, public ITerDamageable
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category="Ter|Suget|Behavior")
	UTerSugetStateTreeComponent* GetBehaviorStateTree() const { return BehaviorStateTree; }
	ATerSuget(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	float GetFollowSpeed() const { return FollowSpeed; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
		bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

	UFUNCTION(BlueprintPure, Category="Ter|Suget|IdlePlay")
	ETerSugetIdlePlay GetIdlePlayAction() const { return IdlePlayAction; }

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Visual")
	USkeletalMeshComponent* GetSugetMesh() const { return SugetMesh; }

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Scan")
	UTerScanComponent* GetScanComponent() const { return ScanComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Scan")
	bool CanScan() const;

	virtual void SetCompanionLeader(AActor* NewLeader) override;

	static constexpr float PingMaximumRange = 3000.0f;
	static constexpr float PingStructureMaximumRange = 5000.0f;

	/** Returns command acceptance. Obstructed routes finish in later ticks; query GetPingRouteStatus for the result. */
	UFUNCTION(BlueprintCallable, Category="Ter|Suget|Ping")
	bool MoveToPing(FVector Location, FVector SurfaceNormal, bool bSurfaceDestination = true);

	UFUNCTION(BlueprintCallable, Category="Ter|Suget|Ping")
	void RecallToLeader();

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Ping")
	bool HasPingDestination() const { return bHasPingDestination; }

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Ping")
	FVector GetPingLocation() const { return PingLocation; }

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Ping")
	ETerSugetPingRouteStatus GetPingRouteStatus() const { return PingRouteStatus; }

	/** Apply editable appearance settings without modifying shared material assets. */
	UFUNCTION(BlueprintCallable, Category="Ter|Suget|Appearance")
	void ApplyAppearance();

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Presentation")
	ETerSugetPresentationState GetPresentationState() const { return PresentationState; }

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Suget|Presentation")
	void OnPresentationStateChanged(ETerSugetPresentationState NewState);

	/** Explicit hook for an interaction system that does not use TerCompanionInterestComponent overlaps. */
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
	virtual bool UsesBehaviorStateTree() const override { return true; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Behavior")
	TObjectPtr<UTerSugetStateTreeComponent> BehaviorStateTree;
	/** Ongoing states loop; the two startled reactions play once before returning/fleeing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Presentation")
	TMap<ETerSugetPresentationState, FTerSugetPresentation> StatePresentations;

	/** Floating music notes while happily inspecting a chest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Suget|Presentation")
	TObjectPtr<UMaterialInterface> ExcitedNoteMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Presentation")
	TObjectPtr<UAnimSequence> HitRightAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Presentation")
	TObjectPtr<UAnimSequence> HitLeftAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Presentation")
	TObjectPtr<UAnimSequence> HitFrontAnimation;

	/** Expression from the face library, restored after the attack reaction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Presentation")
	FName AttackHitExpression = TEXT("Cry");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Presentation", meta=(ClampMin="0.0", Units="cm"))
	float HitDodgeDistance = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|IdlePlay", meta=(ClampMin="1.0", Units="s"))
	float IdlePlayDelay = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|IdlePlay", meta=(ClampMin="80.0", Units="cm"))
	float IdlePlayRadius = 140.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|IdlePlay")
	TObjectPtr<UAnimSequence> IdleBumpAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|IdlePlay")
	TObjectPtr<UAnimSequence> IdleBumpBounceAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|IdlePlay")
	FName IdleBumpRepeatExpression = TEXT("Angry");

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Visual")
	TObjectPtr<USkeletalMeshComponent> SugetMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Scan")
	TObjectPtr<UTerScanComponent> ScanComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Appearance")
	TObjectPtr<UTerSugetPaintComponent> PaintComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Appearance")
	FLinearColor BodyColor = FLinearColor(0.671875f, 0.671875f, 0.671875f, 1.0f);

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


	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void HandleActiveBehaviorChanged(const FTerCompanionBehaviorRequest& PreviousRequest,
		const FTerCompanionBehaviorRequest& NewRequest) override;
	virtual void HandleInterestSourceDetected(AActor* InterestActor, const FVector& InterestLocation) override;
	virtual bool CanNoticeInterestSource() const override;
	virtual float ScoreBehaviorRequest(const FTerCompanionBehaviorRequest& Request) const override;

private:
	bool bHasPingDestination = false;
	FVector PingLocation = FVector::ZeroVector;
	FVector PingMoveGoal = FVector::ZeroVector;
	TArray<FVector> PingWaypoints;
	int32 PingWaypointIndex = 0;
	double NextPingRouteCheckAt = 0.0;
	bool IsPingSegmentClear(const FVector& Start, const FVector& End, FHitResult& Hit) const;
	// Work units are resumable node comparisons/graph steps, not a hard wall-clock guarantee.
	struct FPingRouteBudget
	{
		int32 Queries = 64;
		int32 Operations = 2048;
		double Deadline = 0.0;
		bool HasWork() const;
	};
	enum class EPingRoutePhase : uint8 { None, Direct, AddNodes, Expand, Select, Relax, Reconstruct, Validate, Commit, Done, Failed };
	struct FPingRouteSearch
	{
		EPingRoutePhase Phase = EPingRoutePhase::None;
		FVector Start = FVector::ZeroVector;
		FVector Goal = FVector::ZeroVector;
		float Radius = 0.0f;
		FName Profile;
		TWeakObjectPtr<AActor> Leader;
		TArray<FVector> Nodes;
		TArray<FVector> Candidates;
		TArray<FVector> BestRoute;
		TMap<uint64, float> Edges;
		TSet<TWeakObjectPtr<UPrimitiveComponent>> Expanded;
		TArray<TWeakObjectPtr<UPrimitiveComponent>> Blockers;
		TArray<TWeakObjectPtr<UPrimitiveComponent>> NextBlockers;
		TArray<float> Distances;
		TArray<int32> Previous;
		TArray<bool> Visited;
		float BestDistance = BIG_NUMBER;
		int32 Pass = 0;
		int32 PreviousNodeCount = 2;
		int32 BlockerIndex = 0;
		int32 CandidateIndex = 0;
		int32 CompareIndex = 0;
		int32 SelectIndex = 0;
		int32 Nearest = INDEX_NONE;
		int32 RelaxIndex = 0;
		int32 RouteIndex = 0;
		bool IsActive() const;
		void Reset();
	};
	FPingRouteSearch PingRouteSearch;
	ETerSugetPingRouteStatus PingRouteStatus = ETerSugetPingRouteStatus::None;
	int32 PingShortcutIndex = INDEX_NONE;
	void BeginPingRouteSearch(const FVector& Goal, const FHitResult* DirectHit = nullptr);
	void AdvancePingRouteSearch(FPingRouteBudget& Budget);
	void CancelPingRouteSearch();
	void UpdatePingMovement(float DeltaSeconds);

	friend struct FTerSugetStateTreeAccess;
	friend struct FTerSugetStateTreeTestAccess;
	UFUNCTION()
	void HandlePlayerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	void PlayPlayerHitReaction(const FVector& HitLocation, bool bAttackHit = false);
	void UpdateHitDodge(float DeltaSeconds);
	void UpdateFollowStuckRecovery();
	void UpdateFollowDistanceRecovery();
	/** Nearest reachable spot around the player that the player's camera cannot see. */
	bool TeleportNearLeaderOffscreen();
	bool IsVisibleToLeaderCamera(const FVector& Location, float Radius) const;
	void HandleBossEncounterStarted(FGameplayTag Channel, const FTerBossEncounterMessage& Message);
	void UpdatePlayerCollision();
	void UpdateIdlePlayRequest();
	bool UpdateIdlePlay(float DeltaSeconds);
	using EIdleBumpStage = ETerSugetIdleStage;
	void SetIdleBumpStage(EIdleBumpStage NewStage);
	void StopIdlePlay();

	void UpdateMeshVisibility();
	void UpdateStatePresentation();
	void SetPresentationState(ETerSugetPresentationState NewState);
	void PlayPresentationAnimation();
	void UpdateExcitedNotes(float DeltaSeconds);
	void ClearExcitedNotes();
	void DestroyExcitedNotes();
	UAnimSequence* GetInterestAnimation() const;
	bool IsGreetingPlayer() const;
	float GetReactionDuration(ETerSugetPresentationState State) const;

	void PrepareCurrentBehavior(float DeltaSeconds);
	bool UpdateFollowBehavior(float DeltaSeconds);
	void UpdateServiceBehavior();
	void UpdateFrightenedBehavior(float DeltaSeconds);
	void UpdateLeaderSightMemory();
	void UpdateInterestSight(float DeltaSeconds);
	void BeginLastSeenReturn();
	FVector GetReturnLocation();
	bool UpdateInvestigateMovement();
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
	bool bCoverRequestIsValidation = false;
	TArray<AActor*> GetActiveThreatActors() const;
	void UpdateCoverPresentation(float DeltaSeconds, bool bShouldPeek);
	FRotator GetLeaderFacingRotation() const;
	FVector GetFollowLocation() const;
	bool IsInsideFollowHoldArea() const;
	bool UpdateFollowArrival(float DeltaSeconds, const FVector& FollowLocation);
	void UpdateFollowHover(float DeltaSeconds);
	FVector GetCurrentInterestLocation() const;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow")
	FVector FollowOffset = FVector(-100.0f, -50.0f, 60.0f);

	/** Half-size of the rear waiting box; centered at FollowOffset X/Z and the player's lateral center. */
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.0", Units="cm"))
	FVector FollowHoldHalfExtent = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="1.0", Units="cm"))
	float FollowBrakingDistance = 250.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="1.0", Units="cm"))
	float FollowOvershootDistance = 30.0f;

	/** Visual-only world-space amplitudes; collision and waiting-area checks do not bob. */
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.0", Units="cm"))
	FVector FollowHoverAmplitude = FVector(5.0f, 5.0f, 10.0f);

	float FollowSpeed = 700.0f;

	/** Within this horizontal player distance, share their animated heading even while following. */
	float ShareLeaderFacingDistance = 200.0f;

	/** Smoothly turn toward the player's heading after entering the nearby follow area. */
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.1"))
	float FollowFacingInterpSpeed = 1.5f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.0"))
	float CatchUpSpeed = 1000.0f;

	float CatchUpDistance = 400.0f;

	/** Outside combat, following farther than this from the player teleports near them after FollowTeleportDelay.
	 *  Entering a boss fight from farther than this teleports at once. */
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.0", Units="cm"))
	float FollowTeleportDistance = 1500.0f;

	float FollowTeleportDelay = 1.5f;

	float ResumeFollowDistance = 60.0f;

	float InvestigateSpeed = 1000.0f;

	float InterestOrbitRadius = 120.0f;

	/** Maximum vertical offset above the chest's interest point; keeps the existing height as the ceiling. */
	float InterestHeight = 50.0f;

	/** Minimum offset used when choosing the next inspection point. */
	float InterestMinimumHeight = -30.0f;

	/** Fast movement between stationary chest inspection performances. */
	float InterestRepositionSpeed = 900.0f;

	/** Angular spacing between successive inspection points around the chest. */
	float InterestOrbitStepAngle = 60.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest", meta=(ClampMin="0.0"))
	float InterestAbandonDistance = 2000.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest")
	FVector2D DistractionDelayRange = FVector2D(0.1f, 0.1f);

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Interest", meta=(ClampMin="0.0"))
	float StartledDuration = 0.7f;

	float FrightenedSpeed = 1000.0f;

	float FallbackFleeDistance = 1200.0f;

	float MaximumFallbackFleeDistance = 1500.0f;

	float CoverReevaluationInterval = 1.0f;

	/** An invalid view or exposed body must persist this long before replacing the cover. */
	float CoverInvalidGracePeriod = 1.0f;

	/** Final correction range for exact cover arrival, not an arrival tolerance. */
	float CoverArrivalRadius = 5.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Debug", meta=(DisplayName="엄폐 디버그 표시"))
	bool bShowCoverDebug = false;

	float EncounterRecoveryDelay = 1.25f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Combat", meta=(ClampMin="0.0", ClampMax="80.0"))
	float SidePeekLeanAngle = 52.5f;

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
	FVector LastSeenFollowLocation = FVector::ZeroVector;
	float LeaderSightCheckElapsed = 0.0f;
	float InterestVisibilityElapsed = 0.0f;
	bool bHasLastSeenLeaderLocation = false;
	bool bLeaderVisible = false;
	bool bReturningViaLastSeenLocation = false;
	FVector HideLocation = FVector::ZeroVector;
	UPROPERTY()
	FTerCompanionPeekCoverResult ActiveCover;
	int32 CoverWaypointIndex = 0;
	FString CoverValidationStatus = TEXT("NO COVER");
	double CoverInvalidSince = -1.0;
	FRotator DefaultVisualRelativeRotation = FRotator::ZeroRotator;
	FVector DefaultVisualRelativeLocation = FVector::ZeroVector;
	float FollowHoverWeight = 0.0f;
	enum class EFollowArrivalPhase : uint8 { None, Passing, Returning };
	EFollowArrivalPhase FollowArrivalPhase = EFollowArrivalPhase::None;
	FVector FollowArrivalAnchor = FVector::ZeroVector;
	FVector FollowOvershootGoal = FVector::ZeroVector;
	float FollowArrivalElapsed = 0.0f;
	float InterestOrbitAngle = 0.0f;
	float CurrentInterestHeight = 0.0f;
	float CoverPeekSide = 0.0f;
	double NextIdleDialogueAt = 0.0;
	double NextCoverReevaluationAt = 0.0;
	bool bEncounterActive = false;
	/** Interest, idle play and scan may leave the player on purpose; the first follow frame afterwards skips the delay. */
	bool bTeleportOnFollowResume = false;
	double FarFromLeaderSince = -1.0;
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
	double HitReactionUntil = 0.0;
	FName PreAttackHitExpression;
	FVector HitDodgeDirection = FVector::ZeroVector;
	float HitDodgeElapsed = 0.0f;
	ETerSugetIdlePlay IdlePlayAction = ETerSugetIdlePlay::None;
	double NextIdlePlayAt = 0.0;
	EIdleBumpStage IdleBumpStage = EIdleBumpStage::HomeApproach;
	bool bIdleReturnRequested = false;
	int32 IdleBumpCount = 0;
	float IdleBumpPauseElapsed = 0.0f;
	FVector IdleGroundLocation = FVector::ZeroVector;
	FVector IdleBumpSide = FVector::ForwardVector;
	FVector IdlePlayForward = FVector::ForwardVector;
	FName PreIdlePlayExpression;
	ETerSugetPresentationState PresentationState = ETerSugetPresentationState::Idle;
	double EncounterStartReactionUntil = 0.0;
	ETerCompanionService PendingService = ETerCompanionService::None;

	double DistractionReadyAt = -1.0;
	double StartledReadyAt = -1.0;
	double ServiceReactionReadyAt = -1.0;
	double EncounterRecoveryReadyAt = -1.0;

	TWeakObjectPtr<ATerPlayerController> RegisteredLeaderController;
	FGameplayMessageListenerHandle BossEncounterListener;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialBillboardComponent>> ExcitedNotes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ExcitedNoteMaterials;

	TArray<FVector> ExcitedNoteOrigins;
	TArray<int32> ExcitedNoteCycles;
	TArray<float> ExcitedNoteOpacities;
	TWeakObjectPtr<UMaterialInterface> PooledExcitedNoteMaterial;
	bool bExcitedNotesActive = false;
	float ExcitedNoteElapsed = 0.0f;
};
