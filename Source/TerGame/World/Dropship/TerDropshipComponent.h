#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerDropshipComponent.generated.h"

class ALevelSequenceActor;
class ACharacter;
class UPrimitiveComponent;
class UBrainComponent;
class APawn;
class UCameraShakeSourceComponent;
class ULevelSequence;
class USkeletalMeshComponent;
class UTerEventHostComponent;
struct FStreamableHandle;
struct FTerWorldResetMessage;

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

	/** Spawned cargo still managed by the dropship's walk or alignment. */
	TArray<APawn*> GetSpawnedCargoEnemies() const;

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
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dropship|Flight", meta=(ToolTip="Flight, Arrival, Drop, Depart 마커가 있는 드롭십 시퀀스입니다."))
	TSoftObjectPtr<ULevelSequence> DeliverySequence;

	/** 레벨에 배치된 위치와 회전을 시퀀스의 투하 기준으로 사용합니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Flight")
	bool bOffsetSequenceFromPlacement = true;

	/** 시퀀스에서 저작한 투하 지점입니다. 투하가 원점에 있으면 (0, 0, 0)을 사용합니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Flight", meta=(EditCondition="bOffsetSequenceFromPlacement", Units="cm"))
	FVector SequenceAuthoredLocation = FVector::ZeroVector;

	/** 이 드롭십 BP의 모든 시퀀스 경로와 기체 방향에 적용할 로컬 회전입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dropship|Flight", meta=(EditCondition="bOffsetSequenceFromPlacement"))
	FRotator SequenceRotationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dropship|Flight")
	FName FlightMarker = TEXT("Flight");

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

	/** 스폰 지점에서 문 바깥쪽으로 걸을 거리입니다. 0이면 기존 즉시 투하를 사용합니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0", Units="cm"))
	float CargoWalkDistance = 350.0f;

	/** 카고가 밟을 모든 바닥 충돌 컴포넌트의 공용 태그입니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo")
	FName CargoRampCollisionTag = TEXT("CargoRampFloor");

	/** 카고 스폰 후 투하 종료를 예약하기까지의 최대 대기 시간입니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0.1", Units="s"))
	float CargoWalkTimeout = 2.5f;

	UPROPERTY(EditAnywhere, Category="Dropship|Cargo")
	FName CargoBaseFloorName = TEXT("CargoBaseFloor");

	/** 카고 배치 범위를 지정하는 Box 컴포넌트 이름입니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo")
	FName SpawnCollisionBoxName = TEXT("SpawnCollisionBox");

	/** 카고 스폰 시 적 캡슐 표면 사이에 확보할 최소 수평 간격입니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0", Units="cm"))
	float CargoSpawnClearance = 40.0f;

	/** 낙하 판정과 카고 정렬에 사용하는 Box 컴포넌트 이름입니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo")
	FName CargoActivateZoneName = TEXT("ActivateZone");

	/** ActivateZone에서 정렬하는 적의 캡슐 표면 사이에 확보할 최소 수평 간격입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dropship|Cargo", meta=(ClampMin="0", Units="cm"))
	float CargoAlignmentClearance = 40.0f;

	UPROPERTY(EditAnywhere, Category="Dropship|Cargo")
	TArray<FName> CargoExitSockets = {TEXT("def_porteSocketA"), TEXT("def_porteSocketB"), TEXT("def_porteSocketC")};

	/** 같은 소켓으로 이동하는 카고의 출발 간격입니다. 앞 카고의 도착 여부와 관계없이 적용합니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0", Units="s"))
	float CargoSocketStartInterval = 0.35f;

	/** 적 한 마리가 출발한 뒤 소켓에 도달하기까지의 기본 제한 시간입니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo", meta=(ClampMin="0.1", Units="s"))
	float CargoSocketWalkTimeout = 2.0f;

	/** 소켓 이름별 이동 제한 시간입니다. 비어 있으면 기본 제한 시간을 사용합니다. 단위는 초입니다. */
	UPROPERTY(EditAnywhere, Category="Dropship|Cargo")
	TMap<FName, float> CargoSocketWalkTimeoutOverrides;

private:
	void HandleDeliveryAssetsLoaded();
	void SetState(ETerDropshipState NewState);
	void UpdateDelivery(float DeltaTime);
	void SetDropshipHidden(bool bHidden);
	bool PlayDeliverySequence(ULevelSequence* Sequence);
	void ClearSequence();
	void SpawnNextCargo();
	void SpawnCargoBatch();
	void UpdateCargoWalks(float DeltaTime);
	void SetCargoFloorCollision(bool bEnabled);
	void InitializeCargoFloors();
	void ReleaseWalkingCargo();
	void FinishDelivery();
	/** Stops the delivery; bFailDialogue completes a waiting dialogue Action as failed. */
	void StopDelivery(bool bFailDialogue);
	/** Destroys every cargo enemy this dropship has spawned, with its AI controller. */
	void DestroySpawnedCargo();
	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);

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

	/** Every cargo enemy spawned since the last world reset, across deliveries. Destroyed on reset and EndPlay. */
	TArray<TWeakObjectPtr<APawn>> SpawnedCargo;

	FGameplayMessageListenerHandle ResetListener;

	struct FCargoWalk
	{
		TWeakObjectPtr<ACharacter> Character;
		TWeakObjectPtr<UBrainComponent> PausedBrain;
		FVector StartOffset;
		FName ExitSocket;
		float MoveDeadline = 0.0f;
		TOptional<FVector> ZoneSlot;
		double ZoneGroundHeight = 0.0;
		bool bEnteredActivateZone = false;
		bool bReleasedToFall = false;
		bool bReachedRamp = false;
		bool bWasGrounded = false;
		bool bPreviousRunPhysicsWithoutController = false;
	};

	bool UpdateCargoZoneAlignment(FCargoWalk& Walk, ACharacter& Character);

	TArray<FCargoWalk> WalkingCargo;
	TMap<FName, float> NextCargoStartBySocket;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> CargoFloors;
	UPROPERTY(Transient)
	TObjectPtr<AActor> CargoFloorOwner;
	TWeakObjectPtr<UPrimitiveComponent> CargoBaseFloor;
	TWeakObjectPtr<UPrimitiveComponent> CargoSpawnVolume;
	FTransform CargoActivateZoneTransform = FTransform::Identity;
	FVector CargoActivateZoneExtent = FVector::ZeroVector;

	TArray<TSoftClassPtr<APawn>> PendingCargo;
	TSharedPtr<FStreamableHandle> PreloadHandle;
	bool bAutoStartPending = false;
	TWeakObjectPtr<UCameraShakeSourceComponent> DeliveryShakeSource;

	ETerDropshipState State = ETerDropshipState::Idle;
	FTransform InitialPlacementTransform = FTransform::Identity;
	FFrameTime ArrivalFrame;
	FFrameTime DropFrame;
	FFrameTime DepartFrame;
	float DropTimer = 0.0f;
	float CargoRefillRetryAt = 0.0f;
	int32 DropIndex = 0;
	bool bCancelling = false;
	bool bSequenceFinished = false;
	bool bCargoStaged = false;
};
