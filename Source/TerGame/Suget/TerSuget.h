// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Suget/TerCompanion.h"
#include "Suget/TerCompanionPeekCoverComponent.h"
#include "Combat/Damage/TerDamageable.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Suget/TerSugetPingComponent.h"
#include "TerSuget.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture2D;
class UAnimSequence;

class ATerPlayerController;

class UTerSugetStateTreeComponent;

class UTerScanComponent;
class UTerSugetPaintComponent;
class UTerSugetIdlePlayComponent;
class UTerSugetExcitedNotesComponent;
class UTerSugetEncounterEscapeComponent;
class UTerSugetChestDiscoveryComponent;

struct FTerBossEncounterMessage;
struct FTerCombatStateMessage;
struct FTerCombatOpponentsMessage;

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
	ATerSuget(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// --- 오버라이드 -----------------------------
	virtual void Tick(float DeltaSeconds) override;

	virtual void OnConstruction(const FTransform& Transform) override;

	virtual void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
		bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;

	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

	virtual void SetCompanionLeader(AActor* NewLeader) override;

	// --- 컴포넌트 호출 함수 -----------------------------
	/** Returns command acceptance. Obstructed routes finish in later ticks; query GetPingRouteStatus for the result. */
	UFUNCTION(BlueprintCallable, Category="Ter|Suget|Ping")
	bool MoveToPing(FVector Location, FVector SurfaceNormal, bool bSurfaceDestination = true);

	UFUNCTION(BlueprintCallable, Category="Ter|Suget|Ping")
	void RecallToLeader();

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

	// --- 델리게이트 -----------------------------
	UPROPERTY(BlueprintAssignable, Category="Ter|Suget")
	FTerSugetDialogueRequested OnIdleDialogueRequested;

	UPROPERTY(BlueprintAssignable, Category="Ter|Suget")
	FTerSugetReaction OnStartled;

	// --- Blueprint 이벤트 -----------------------------
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Suget|Presentation")
	void OnPresentationStateChanged(ETerSugetPresentationState NewState);

	// --- 게터 -----------------------------
	UFUNCTION(BlueprintPure, Category="Ter|Suget|Behavior")
	UTerSugetStateTreeComponent* GetBehaviorStateTree() const { return BehaviorStateTree; }

	UFUNCTION(BlueprintPure, Category="Ter|Suget|IdlePlay")
	ETerSugetIdlePlay GetIdlePlayAction() const;

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Visual")
	USkeletalMeshComponent* GetSugetMesh() const { return SugetMesh; }

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Scan")
	UTerScanComponent* GetScanComponent() const { return ScanComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Scan")
	bool CanScan() const;

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Ping")
	bool HasPingDestination() const;

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Ping")
	FVector GetPingLocation() const;

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Ping")
	ETerSugetPingRouteStatus GetPingRouteStatus() const;

	UFUNCTION(BlueprintPure, Category="Ter|Suget|Presentation")
	ETerSugetPresentationState GetPresentationState() const { return PresentationState; }

	UFUNCTION(BlueprintPure, Category="Ter|Suget")
	bool IsFrightened() const { return bEncounterActive; }

	float GetFollowSpeed() const { return FollowSpeed; }

	// --- 상수 -----------------------------
	static constexpr float PingMaximumRange = 3000.0f;
	static constexpr float PingStructureMaximumRange = 5000.0f;

protected:
	// --- 오버라이드 -----------------------------
	virtual bool UsesBehaviorStateTree() const override { return true; }
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void HandleActiveBehaviorChanged(const FTerCompanionBehaviorRequest& PreviousRequest,
		const FTerCompanionBehaviorRequest& NewRequest) override;
	virtual void HandleInterestSourceDetected(AActor* InterestActor, const FVector& InterestLocation) override;
	virtual bool CanNoticeInterestSource() const override;
	virtual float ScoreBehaviorRequest(const FTerCompanionBehaviorRequest& Request) const override;

	// --- 기본 컴포넌트 -----------------------------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Behavior")
	TObjectPtr<UTerSugetStateTreeComponent> BehaviorStateTree;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Visual")
	TObjectPtr<USkeletalMeshComponent> SugetMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Scan")
	TObjectPtr<UTerScanComponent> ScanComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Appearance")
	TObjectPtr<UTerSugetPaintComponent> PaintComponent;

	// --- 상태 연출 설정 -----------------------------
	/** Ongoing states loop; the two startled reactions play once before returning/fleeing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Suget|Presentation")
	TMap<ETerSugetPresentationState, FTerSugetPresentation> StatePresentations;

	/** Floating music notes while happily inspecting a chest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Suget|Presentation")
	TObjectPtr<UMaterialInterface> ExcitedNoteMaterial;

	// --- 플레이어 피격 연출 설정 -----------------------------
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

	// --- 유휴 행동 설정 -----------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Presentation|Idle Play", meta=(ClampMin="1.0", Units="s"))
	float IdlePlayDelay = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Presentation|Idle Play", meta=(ClampMin="80.0", Units="cm"))
	float IdlePlayRadius = 140.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Presentation|Idle Play|Idle Lists")
	TObjectPtr<UAnimSequence> IdleBumpAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Presentation|Idle Play|Idle Lists")
	TObjectPtr<UAnimSequence> IdleBumpBounceAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Presentation|Idle Play")
	FName IdleBumpRepeatExpression = TEXT("Angry");

private:
	// --- 행동 진행 -----------------------------
	void PrepareCurrentBehavior(float DeltaSeconds);

	// --- 핑 -----------------------------
	void PrepareForPing();
	void UpdatePingMovement(float DeltaSeconds);

	// --- 추종 및 복귀 -----------------------------
	bool UpdateFollowBehavior(float DeltaSeconds);
	void UpdateReturnToOwnerBehavior();
	void UpdateLeaderSightMemory();
	void BeginLastSeenReturn();
	FVector GetReturnLocation();
	void UpdateFollowStuckRecovery();
	void UpdateFollowDistanceRecovery();
	void UpdateHardLeashRecovery();

	/** Nearest reachable spot around the player that the player's camera cannot see. */
	bool TeleportNearLeaderOffscreen();

	bool IsVisibleToLeaderCamera(const FVector& Location, float Radius) const;
	FRotator GetLeaderFacingRotation() const;
	FVector GetFollowLocation() const;
	bool IsInsideFollowHoldArea() const;
	bool UpdateFollowArrival(float DeltaSeconds, const FVector& FollowLocation);
	void UpdateFollowHover(float DeltaSeconds);

	// --- 관심 대상 조사 -----------------------------
	void UpdateInterestSight(float DeltaSeconds);
	bool UpdateInvestigateMovement();
	void StartDelayedInterestBreak();
	void RealizeLeaderIsGone();
	void FinishStartledReaction();
	FVector GetCurrentInterestLocation() const;

	// --- 몬스터 조우 및 엄폐 -----------------------------
	void SyncLeaderCombat();
	void HandleLeaderCombatState(FGameplayTag Channel, const FTerCombatStateMessage& Message);
	void HandleLeaderCombatOpponents(FGameplayTag Channel, const FTerCombatOpponentsMessage& Message);
	void HandleBossEncounterStarted(FGameplayTag Channel, const FTerBossEncounterMessage& Message);
	void BeginFrightenedResponse(AActor* ThreatActor, const FVector& SuggestedHideLocation, bool bHasSuggestedHideLocation);
	void UpdateFrightenedBehavior(float DeltaSeconds);
	void FinishEncounterRecovery();

	// --- 플레이어 충돌 및 피격 -----------------------------
	UFUNCTION()
	void HandlePlayerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	void UpdatePlayerCollision();
	void PlayPlayerHitReaction(const FVector& HitLocation, bool bAttackHit = false);
	void UpdateHitDodge(float DeltaSeconds);

	// --- 유휴 행동 및 대사 -----------------------------
	bool UpdateIdlePlay(float DeltaSeconds);
	void UpdateIdleDialogue();

	// --- 표정 및 연출 -----------------------------
	void UpdateMeshVisibility();
	void UpdateStatePresentation();
	void SetPresentationState(ETerSugetPresentationState NewState);
	void PlayPresentationAnimation();
	void UpdateExcitedNotes(float DeltaSeconds);
	UAnimSequence* GetInterestAnimation() const;
	bool IsGreetingPlayer() const;
	float GetReactionDuration(ETerSugetPresentationState State) const;
	void UpdateCoverPresentation(float DeltaSeconds, bool bShouldPeek);

	// --- 기능 컴포넌트 -----------------------------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Ping", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerSugetPingComponent> PingComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Presentation", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerSugetExcitedNotesComponent> ExcitedNotesComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Behavior", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerSugetChestDiscoveryComponent> ChestDiscoveryComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Behavior", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerSugetEncounterEscapeComponent> EncounterEscapeComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation|Idle Play", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerSugetIdlePlayComponent> IdlePlayComponent;

	// 기존 BP의 엄폐 참조. 조우 컴포넌트와 동일한 인스턴스를 가리킨다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Suget|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerCompanionPeekCoverComponent> PeekCoverFinder;

	// --- 추종 설정 -----------------------------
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

	/** Farther than this from the player teleports near them at once, regardless of behavior, combat or ping.
	 *  Skipped while a cinematic owns the player's camera. */
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.0", Units="cm"))
	float HardLeashTeleportDistance = 5000.0f;

	/** Throttles retries while every spot near the player is obstructed or on screen. */
	double NextHardLeashAttemptTime = 0.0;

	float FollowTeleportDelay = 1.5f;
	float ResumeFollowDistance = 60.0f;

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Follow", meta=(ClampMin="0.0", DisplayName="Return To Owner Distance", Units="cm"))
	float ServiceUseDistance = 250.0f;

	// --- 관심 대상 조사 설정 -----------------------------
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

	// --- 몬스터 조우 및 엄폐 설정 -----------------------------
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

	// --- 유휴 대사 설정 -----------------------------
	UPROPERTY(EditAnywhere, Category="Ter|Suget|Dialogue")
	FVector2D IdleDialogueDelayRange = FVector2D(12.0f, 24.0f);

	UPROPERTY(EditAnywhere, Category="Ter|Suget|Dialogue")
	TArray<FText> IdleDialogueLines;

	// --- 추종 및 복귀 상태 -----------------------------
	FVector LastSeenFollowLocation = FVector::ZeroVector;
	float LeaderSightCheckElapsed = 0.0f;
	bool bHasLastSeenLeaderLocation = false;
	bool bLeaderVisible = false;
	bool bReturningViaLastSeenLocation = false;
	enum class EFollowArrivalPhase : uint8 { None, Passing, Returning };
	EFollowArrivalPhase FollowArrivalPhase = EFollowArrivalPhase::None;
	FVector FollowArrivalAnchor = FVector::ZeroVector;
	FVector FollowOvershootGoal = FVector::ZeroVector;
	float FollowArrivalElapsed = 0.0f;

	/** Interest, idle play and scan may leave the player on purpose; the first follow frame afterwards skips the delay. */
	bool bTeleportOnFollowResume = false;

	double FarFromLeaderSince = -1.0;
	bool bReturningFromInterest = false;
	bool bReturningFromCombat = false;

	// --- 관심 대상 조사 상태 -----------------------------
	UPROPERTY()
	TObjectPtr<AActor> InterestTarget;
	FVector CachedInterestLocation = FVector::ZeroVector;
	float InterestOrbitAngle = 0.0f;
	float CurrentInterestHeight = 0.0f;
	bool bDistractionTimerActive = false;
	bool bOrbitingInterest = false;
	bool bMovingBetweenInterestPoints = false;
	bool bInterestActionStarted = false;
	int32 InterestAnimationIndex = 0;
	double DistractionReadyAt = -1.0;
	double StartledReadyAt = -1.0;

	// --- 몬스터 조우 및 엄폐 상태 -----------------------------
	UPROPERTY()
	TObjectPtr<AActor> CurrentThreat;
	FVector HideLocation = FVector::ZeroVector;

	UPROPERTY()
	FTerCompanionPeekCoverResult ActiveCover;

	int32 CoverWaypointIndex = 0;
	FString CoverValidationStatus = TEXT("NO COVER");
	double CoverInvalidSince = -1.0;
	float CoverPeekSide = 0.0f;
	bool bEncounterActive = false;
	bool bUsingPeekCover = false;
	double EncounterStartReactionUntil = 0.0;
	double EncounterRecoveryReadyAt = -1.0;

	// --- 플레이어 피격 상태 -----------------------------
	double HitReactionUntil = 0.0;
	FName PreAttackHitExpression;
	FVector HitDodgeDirection = FVector::ZeroVector;
	float HitDodgeElapsed = 0.0f;

	// --- 유휴 행동 및 대사 상태 -----------------------------
	double NextIdleDialogueAt = 0.0;

	// --- 표정 및 연출 상태 -----------------------------
	FRotator DefaultVisualRelativeRotation = FRotator::ZeroRotator;
	FVector DefaultVisualRelativeLocation = FVector::ZeroVector;
	float FollowHoverWeight = 0.0f;
	bool bPresentationInitialized = false;
	bool bPlayingAlternateAnimation = false;
	ETerSugetPresentationState PresentationState = ETerSugetPresentationState::Idle;

	// --- 런타임 연결 -----------------------------
	TWeakObjectPtr<ATerPlayerController> RegisteredLeaderController;
	FGameplayMessageListenerHandle BossEncounterListener;
	FGameplayMessageListenerHandle LeaderCombatStateListener;
	FGameplayMessageListenerHandle LeaderCombatOpponentsListener;

	// --- 내부 접근 허용 -----------------------------
	friend class UTerSugetIdlePlayComponent;
	friend class UTerSugetPingComponent;
	friend class UTerSugetChestDiscoveryComponent;
	friend class UTerSugetEncounterEscapeComponent;
	friend struct FTerSugetStateTreeAccess;
	friend struct FTerSugetStateTreeTestAccess;
};
