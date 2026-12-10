#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "TimerManager.h"
#include "TerEventCinematicReceiverComponent.generated.h"

class UTerEventHostComponent;
class ATerPlayerController;
class ALevelSequenceActor;
class APlayerCameraManager;
class APawn;
class UCharacterMovementComponent;
class UTerTimeControlSubsystem;
class UAbilitySystemComponent;
struct FStreamableHandle;
enum class ETerWorldStreamingStatus : uint8;

/** Exact PlayCinematic completion owner; the host still owns the Dialogue session and roles. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEventCinematicReceiverComponent : public UActorComponent, public ITerDialogueActionReceiver
{
	GENERATED_BODY()

public:
	UTerEventCinematicReceiverComponent();

	/** Reserved sequence binding tag bound to the session player's pawn, which keeps its last-frame transform. */
	static const FName PlayerBindingTag;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void ShutdownReceiver();
	bool IsReceiverReady() const;

	virtual bool SupportsDialogueActionSkip_Implementation(const FTerDialogueActionRequest& Request) const override;
	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled) override;

private:
	void HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void HandleSkip(FGameplayTag Channel, const FTerDialogueActionSkipRequest& Request);
	void PlayLoadedSequence(FGuid RequestId);
	bool CanSkipActiveCinematic() const;
	bool RequestActiveCinematicSkip();
	void StartLoadingGate(FGuid RequestId);
	void LoadingDefinitionLoaded(FGuid RequestId);
	void HandleLoadingFinished(FGuid RequestId, ETerWorldStreamingStatus Status);
	void FailLoadingGate(FText Error);
	bool IsSkipLoadingReady() const;
	void TryFinishAfterSequence();
	void BeginCameraReturn();
	void FinishReturn();
	/** Undoes this receiver's player CMC tick stop and hit-stop suppression; idempotent. */
	void RestorePlayerMovement();
	/** Adds or removes this receiver's player invulnerability tag on the session pawn's ASC; idempotent. */
	void SetPlayerInvulnerable(bool bInvulnerable);
	void RejectAction(FTerDialogueActionRequest Request, FText Error);
	void FailActive(FText Error);
	void Cleanup(bool bKeepPreload = false);
	void ClearSequence();
	void SetHUDSuppressed(bool bSuppress);

	UFUNCTION()
	void HandleSequenceFinished();

	UFUNCTION()
	void HandleSequenceActorDestroyed(AActor* Actor);

	UFUNCTION()
	void HandlePlayerEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);

	/** Event host component on the same actor; the owning actor is the registered TargetActor. */
	UPROPERTY(Transient)
	TObjectPtr<UTerEventHostComponent> Host;

	UPROPERTY(Transient)
	FTerDialogueActionRequest ActiveRequest;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;

	TWeakObjectPtr<ATerPlayerController> PlayerController;
	TWeakObjectPtr<APlayerCameraManager> CameraManager;
	TWeakObjectPtr<APawn> BoundPlayerPawn;
	TWeakObjectPtr<UCharacterMovementComponent> BoundPlayerMovement;
	TWeakObjectPtr<UTerTimeControlSubsystem> HitStopSuppressionSubsystem;
	/** ASC that holds this receiver's invulnerability tag; removal targets it even if the pawn changes. */
	TWeakObjectPtr<UAbilitySystemComponent> InvulnerableAbilitySystem;
	bool bRestorePlayerMovementTick = false;
	FVector FinalPawnLocation = FVector::ZeroVector;
	FRotator FinalPawnRotation = FRotator::ZeroRotator;
	bool bHasFinalPawnTransform = false;
	TSharedPtr<FStreamableHandle> SequenceLoad;
	TSharedPtr<FStreamableHandle> LoadingDefinitionLoad;
	FDelegateHandle LoadingHandle;
	FGuid PreloadId;
	TSet<FGuid> PreloadFlows;
	FTimerHandle LoadingTimer;
	FText LoadingError;
	FTimerHandle ReturnTimer;
	FGuid SkipRequestId;
	FGameplayMessageListenerHandle ActionListener;
	FGameplayMessageListenerHandle SkipListener;
	bool bRegistered = false;
	bool bShuttingDown = false;
	bool bHasRequest = false;
	bool bSequencePlaying = false;
	bool bReturning = false;
	bool bHUDSuppressed = false;
	bool bOwnsFade = false;
	bool bLoadingReady = true;
	bool bLoadingFailed = false;
	bool bSequenceFinished = false;
};
