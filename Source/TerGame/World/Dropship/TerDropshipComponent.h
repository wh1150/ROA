#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerDropshipComponent.generated.h"

class ALevelSequenceActor;
class APawn;
class UCameraShakeSourceComponent;
class ULevelSequence;
class USkeletalMeshComponent;
class UTerEventHostComponent;
struct FStreamableHandle;

UENUM(BlueprintType)
enum class ETerDropshipState : uint8
{
	Idle,
	Arriving,
	Hovering UMETA(Hidden),
	DoorOpening UMETA(Hidden),
	Dropping,
	AfterDrop,
	DoorClosing UMETA(Hidden),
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
 * Plays a single delivery sequence and repeats its drop range while cargo remains.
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

	// --- 하나의 시퀀스에서 진입, 투하 반복, 출발을 재생한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dropship|Flight", meta=(ToolTip="Arrival, Drop, Depart 마커가 있는 드롭십 시퀀스입니다."))
	TSoftObjectPtr<ULevelSequence> DeliverySequence;

	/** 레벨에 배치된 위치와 회전을 시퀀스의 투하 기준으로 사용합니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Flight")
	bool bOffsetSequenceFromPlacement = true;

	/** 시퀀스에서 저작한 투하 지점입니다. 투하가 원점에 있으면 (0, 0, 0)을 사용합니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Flight", meta=(EditCondition="bOffsetSequenceFromPlacement", Units="cm"))
	FVector SequenceAuthoredLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dropship|Flight")
	FName ArrivalMarker = TEXT("Arrival");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dropship|Flight")
	FName DropMarker = TEXT("Drop");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dropship|Flight")
	FName DepartMarker = TEXT("Depart");

	/** Optional actor binding tag in the delivery sequence and its sub-sequences. */
	UPROPERTY(EditAnywhere, Category="Dropship|Flight")
	FName SequenceBindingTag;

	UPROPERTY(EditAnywhere, Category="Dropship|Flight")
	bool bHiddenUntilDelivery = true;

	/** BeginPlay에서 시퀀스와 카고를 준비한 뒤 자동으로 투하를 시작합니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Flight")
	bool bAutoStart = false;

	UPROPERTY(EditAnywhere, Category="Dropship|Flight")
	bool bHideAfterDeparture = true;

	// ---- Cargo ---------------------------------------------------------------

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

	/** 카고 캐릭터가 드롭십 문 바깥쪽으로 뛰어나가는 수평 속도입니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0", Units="cm/s"))
	float CargoLaunchForwardSpeed = 250.0f;

	/** 카고 캐릭터가 뛰어오르는 수직 속도입니다. 두 속도가 0이면 기존 투하 방식으로 동작합니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0", Units="cm/s"))
	float CargoLaunchUpSpeed = 120.0f;

private:
	void HandleDeliveryAssetsLoaded();
	void SetState(ETerDropshipState NewState);
	void UpdateDelivery(float DeltaTime);
	void SetDropshipHidden(bool bHidden);
	bool PlayDeliverySequence(ULevelSequence* Sequence);
	void ClearSequence();
	void SpawnNextCargo();
	void FinishDelivery();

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

	TArray<TSoftClassPtr<APawn>> PendingCargo;
	TSharedPtr<FStreamableHandle> PreloadHandle;
	bool bAutoStartPending = false;
	TWeakObjectPtr<UCameraShakeSourceComponent> DeliveryShakeSource;

	ETerDropshipState State = ETerDropshipState::Idle;
	FTransform InitialPlacementTransform = FTransform::Identity;
	FFrameTime DropFrame;
	FFrameTime DepartFrame;
	float DropTimer = 0.0f;
	int32 DropIndex = 0;
	bool bCancelling = false;
	bool bSequenceFinished = false;
};
