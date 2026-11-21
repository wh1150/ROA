#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerDropshipComponent.generated.h"

class ALevelSequenceActor;
class APawn;
class ULevelSequence;
class USkeletalMeshComponent;
class UTerDropshipAnimInstance;
class UTerEventHostComponent;
struct FStreamableHandle;

UENUM(BlueprintType)
enum class ETerDropshipState : uint8
{
	Idle,
	Arriving,
	Hovering,
	DoorOpening,
	Dropping,
	AfterDrop,
	DoorClosing,
	Departing,
	Finished
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDropshipCargo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dropship")
	TSoftClassPtr<APawn> EnemyClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dropship", meta=(ClampMin="1"))
	int32 Count = 1;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerDropshipEvent);
DECLARE_MULTICAST_DELEGATE_OneParam(FTerDropshipNativeEvent, class UTerDropshipComponent*);

/**
 * Flies the owning dropship A -> B (Level Sequence or points), opens the ramp, drops cargo enemies,
 * closes the ramp and leaves. Booster angle and rear flame size follow the actual motion every frame,
 * so they also react when a Sequence or anything else moves the actor.
 *
 * Dialogue: listens on the DropshipDelivery message channel itself and registers as that Action's
 * completion owner on every event host that binds this dropship in a role. The host's event receiver is untouched.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerDropshipComponent : public UActorComponent, public ITerDialogueActionReceiver
{
	GENERATED_BODY()

public:
	UTerDropshipComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled) override;

	/** Event host actors whose dialogues may call this dropship. Empty finds hosts that bind this actor in a role. */
	UPROPERTY(EditInstanceOnly, Category="Dropship|Dialogue")
	TArray<TSoftObjectPtr<AActor>> EventHosts;

	/** Starts the whole delivery. Returns false while one is already running. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Dropship")
	bool StartDelivery();

	/** Stops any delivery, removes the sequence and hides the dropship if it hides when idle. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Dropship")
	void CancelDelivery();

	UFUNCTION(BlueprintPure, Category="Ter|Dropship")
	ETerDropshipState GetDeliveryState() const { return State; }

	UFUNCTION(BlueprintPure, Category="Ter|Dropship")
	const TArray<APawn*>& GetDroppedEnemies() const { return DroppedEnemies; }

	UPROPERTY(BlueprintAssignable, Category="Ter|Dropship")
	FTerDropshipEvent OnArrived;

	/** Every cargo enemy has been spawned. */
	UPROPERTY(BlueprintAssignable, Category="Ter|Dropship")
	FTerDropshipEvent OnCargoDropped;

	UPROPERTY(BlueprintAssignable, Category="Ter|Dropship")
	FTerDropshipEvent OnDeliveryFinished;

	FTerDropshipNativeEvent OnCargoDroppedNative;
	FTerDropshipNativeEvent OnDeliveryEndedNative;

	// ---- Flight ---------------------------------------------------------------

	/** Flown A -> B when set. Bind the dropship by possession or with SequenceBindingTag. */
	UPROPERTY(EditAnywhere, Category="Dropship|Flight")
	TSoftObjectPtr<ULevelSequence> ArriveSequence;

	/** Flown B -> exit when set; otherwise the dropship flies to ExitPoint. */
	UPROPERTY(EditAnywhere, Category="Dropship|Flight")
	TSoftObjectPtr<ULevelSequence> DepartSequence;

	/** Optional binding tag in the sequences; None relies on the sequence possessing this actor. */
	UPROPERTY(EditAnywhere, Category="Dropship|Flight")
	FName SequenceBindingTag;

	// Hard references on purpose: World Partition loads referenced actors together with the dropship,
	// so far-away A/C points are resolvable when the delivery starts.

	/** A: start transform when ArriveSequence is not set. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dropship|Flight")
	TObjectPtr<AActor> StartPoint;

	/** B: hover/drop transform when ArriveSequence is not set. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dropship|Flight")
	TObjectPtr<AActor> DropPoint;

	/** C: exit transform when DepartSequence is not set. Empty keeps hovering at B. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Dropship|Flight")
	TObjectPtr<AActor> ExitPoint;

	UPROPERTY(EditAnywhere, Category="Dropship|Flight", meta=(ClampMin="0.1", Units="s"))
	float ArriveDuration = 4.0f;

	/** Higher arrives faster and brakes harder near B. */
	UPROPERTY(EditAnywhere, Category="Dropship|Flight", meta=(ClampMin="1.0"))
	float ArriveEaseExponent = 3.0f;

	UPROPERTY(EditAnywhere, Category="Dropship|Flight", meta=(ClampMin="0.1", Units="s"))
	float DepartDuration = 4.0f;

	/** Higher leaves slower at first and accelerates harder. */
	UPROPERTY(EditAnywhere, Category="Dropship|Flight", meta=(ClampMin="1.0"))
	float DepartEaseExponent = 2.5f;

	UPROPERTY(EditAnywhere, Category="Dropship|Flight", meta=(ClampMin="0", Units="cm"))
	float HoverBobAmplitude = 20.0f;

	UPROPERTY(EditAnywhere, Category="Dropship|Flight", meta=(ClampMin="0", Units="s"))
	float HoverBobPeriod = 3.0f;

	UPROPERTY(EditAnywhere, Category="Dropship|Flight")
	bool bHiddenUntilDelivery = true;

	UPROPERTY(EditAnywhere, Category="Dropship|Flight")
	bool bHideAfterDeparture = true;

	// ---- Ramp and cargo -------------------------------------------------------

	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0", Units="s"))
	float HoverBeforeDoor = 0.6f;

	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0.05", Units="s"))
	float DoorOpenTime = 1.6f;

	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0.05", Units="s"))
	float DoorCloseTime = 1.4f;

	/** -62 lowers the ramp just above the landing pad bottom. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(Units="deg"))
	float DoorOpenAngle = -62.0f;

	UPROPERTY(EditAnywhere, Category="Dropship|Cargo")
	TArray<FTerDropshipCargo> Cargo;

	/** Door spawn point in mesh space (ship nose is +Y, the ramp is at the nose). */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo")
	FVector DropOffset = FVector(0.0, 2750.0, 450.0);

	/**
	 * Optional spawn points in mesh space, cycled in order for each enemy.
	 * Empty uses five lanes across the door around DropOffset.
	 */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo")
	TArray<FVector> DropOffsets;

	/** Distance from DropOffset to the outer lanes of the automatic door lanes. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0", Units="cm"))
	float DropSpacing = 180.0f;

	/** Small random offset added to every spawn point so the drop does not look gridded. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0", Units="cm"))
	float DropSpread = 40.0f;

	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0", Units="s"))
	float DropInterval = 0.35f;

	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0", Units="s"))
	float DepartDelayAfterDrop = 1.5f;

	// ---- Boosters and flames --------------------------------------------------

	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(Units="deg"))
	float BoosterForwardAngle = -32.0f;

	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(Units="deg"))
	float BoosterHoverAngle = 58.0f;

	/** 148 points the exhaust forward; past ~100 the booster mesh crosses the lower rail. */
	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(Units="deg"))
	float BoosterBackwardAngle = 148.0f;

	/** At or below this forward speed the dropship counts as hovering. */
	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(ClampMin="0", Units="cm/s"))
	float HoverSpeed = 150.0f;

	/** Forward speed at which the booster reaches the full forward/backward angle. */
	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(ClampMin="1", Units="cm/s"))
	float FullTiltSpeed = 1500.0f;

	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(ClampMin="0"))
	float BoosterTurnSpeed = 3.0f;

	/** Rear flames (child actors attached to Boost_Upper/Lower sockets) use this size while cruising or hovering. */
	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(ClampMin="0"))
	float RearFlameCruiseSize = 1.0f;

	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(ClampMin="0"))
	float RearFlameMaxSize = 1.8f;

	/** Used while braking or reversing. */
	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(ClampMin="0"))
	float RearFlameMinSize = 0.35f;

	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(ClampMin="1", Units="cm/s^2"))
	float FullFlameAcceleration = 600.0f;

	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(ClampMin="0", Units="s"))
	float FlameResponseTime = 0.25f;

	/** Flame actor spawned on each front booster; it must expose SetBoostSize(NewSize). */
	UPROPERTY(EditAnywhere, Category="Dropship|Boosters")
	TSubclassOf<AActor> FrontFlameClass;

	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(ClampMin="0"))
	float FrontFlameScale = 0.6f;

	UPROPERTY(EditAnywhere, Category="Dropship|Boosters", meta=(ClampMin="0"))
	float FrontFlameSize = 1.0f;

	/** Rotation from the front socket to the flame actor; the flame fires along its +X, the sockets aim +Z. */
	UPROPERTY(EditAnywhere, Category="Dropship|Boosters")
	FRotator FrontFlameRotation = FRotator(90.0f, 0.0f, 0.0f);

private:
	struct FFlameTarget
	{
		TWeakObjectPtr<AActor> Actor;
		UFunction* Function = nullptr;
	};

	void SetState(ETerDropshipState NewState);
	void UpdateMotion(float DeltaTime);
	void UpdateDelivery(float DeltaTime);
	void UpdateBoosterAndFlames(float DeltaTime);
	void GatherRearFlames();
	void SpawnFrontFlames();
	void ApplyFlameSize(const FFlameTarget& Target, float Size) const;
	void SetDropshipHidden(bool bHidden);
	void BeginArrive();
	void BeginDepart();
	bool PlaySequence(ULevelSequence* Sequence, bool bArrive);
	void ClearSequence();
	void SpawnNextCargo();
	void FinishDelivery();
	FTransform GetPointTransform(const AActor* Point, const TCHAR* Label, bool& bOutValid) const;

	UFUNCTION()
	void HandleSequenceFinished();

	void RegisterDialogueRoute();
	void UnregisterDialogueRoute();
	void HandleDialogueAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void CompleteDialogueAction(bool bSucceeded, FText Error);
	void RejectDialogueAction(const FTerDialogueActionRequest& Request, FText Error);

	/** Hosts this component is registered on as the DropshipDelivery completion owner. */
	TArray<TWeakObjectPtr<UTerEventHostComponent>> RoutedHosts;

	UPROPERTY(Transient)
	FTerDialogueActionRequest DialogueRequest;

	FGameplayMessageListenerHandle DialogueListener;
	FTimerHandle DialogueRouteRetry;
	int32 DialogueRouteAttempts = 0;
	bool bDialogueRegistered = false;
	bool bHasDialogueRequest = false;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;

	UPROPERTY(Transient)
	TArray<TObjectPtr<APawn>> DroppedEnemies;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> FrontFlames;

	TArray<FFlameTarget> RearFlameTargets;
	TArray<FFlameTarget> FrontFlameTargets;
	TArray<TSoftClassPtr<APawn>> PendingCargo;
	TSharedPtr<FStreamableHandle> PreloadHandle;

	ETerDropshipState State = ETerDropshipState::Idle;
	float StateTime = 0.0f;
	float DropTimer = 0.0f;
	float BobTime = 0.0f;
	int32 DropIndex = 0;
	bool bStayedAtDrop = false;
	bool bCancelling = false;
	FTransform FlightFrom;
	FTransform FlightTo;
	FTransform HoverBase;
	FTransform SequenceFinalTransform;
	bool bSequenceIsArrive = false;
	bool bSequenceFinished = false;
	bool bFlyingByPoints = false;

	FVector PreviousLocation = FVector::ZeroVector;
	FVector SmoothedVelocity = FVector::ZeroVector;
	FVector PreviousVelocity = FVector::ZeroVector;
	FVector SmoothedAcceleration = FVector::ZeroVector;
	bool bHasMotionSample = false;
	float ForwardSpeed = 0.0f;
	float ForwardAcceleration = 0.0f;
	float BoosterAngle = 0.0f;
	float RearFlameSize = 1.0f;
	float AppliedRearFlameSize = -1.0f;
	float DoorAngle = 0.0f;
};
