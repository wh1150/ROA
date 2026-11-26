#pragma once

#include "Components/ActorComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"
#include "World/Event/TerEventRole.h"
#include "TerEventHostComponent.generated.h"

class APlayerController;
class APawn;
class UAbilitySystemComponent;
class UTerDialoguePlaybackPolicy;
class UTerDialoguePlaybackSession;
class UTerDialogueScriptDataAsset;
class UTerEventReceiverComponent;
class UTerEventCinematicReceiverComponent;
class UTerEventTransitionReceiverComponent;
class UTerEventUIReceiverComponent;
class UTerEventTrainingReceiverComponent;
class UTerEventObjectiveReceiverComponent;
class UTerWorldProgressComponent;
enum class ETerDialoguePlaybackState : uint8;
struct FStreamableHandle;
struct FTerWorldResetMessage;

UENUM(BlueprintType)
enum class ETerEventHostState : uint8
{
	NotStarted,
	Running,
	Completed
};

UENUM(BlueprintType)
enum class ETerEventSessionResult : uint8
{
	Completed,
	Failed,
	Cancelled
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerEventSessionEnded, ETerEventSessionResult, Result);

/**
 * Event lifetime, Script and role bindings on any actor.
 * The same actor carries one Event Receiver and one Cinematic Receiver; add one World Progress component for one-shot events.
 * The owning actor is the session TargetActor. This component is the session Owner.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEventHostComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerEventHostComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * Published after session cleanup and progress recording; never during teardown or a rejected start.
	 * External progress can cancel a Script while leaving the host Completed. Reset callbacks cannot restart it.
	 */
	UPROPERTY(BlueprintAssignable, Category="Ter|Event Host")
	FTerEventSessionEnded OnSessionEnded;

	/** First event host component on Actor. Only that component initializes; more than one per actor is invalid. */
	UFUNCTION(BlueprintPure, Category="Ter|Event Host", meta=(DefaultToSelf="Actor"))
	static UTerEventHostComponent* FindHostComponent(const AActor* Actor);

	/** StartingPlayer must be a local Pawn or PlayerController in this World. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Event Host")
	bool StartEvent(AActor* StartingPlayer);

	UFUNCTION(BlueprintPure, Category="Ter|Event Host")
	bool CanStartEvent() const;

	UFUNCTION(BlueprintPure, Category="Ter|Event Host")
	ETerEventHostState GetEventState() const;

	/** Direct lookup; validates every bound actor before returning any targets. */
	bool ResolveRole(const FTerEventRole& RoleReference, TArray<AActor*>& OutActors, FText& OutError) const;
	bool OwnsRunningSession(FGuid SessionId) const;
	APawn* GetSessionPlayerPawn(FGuid SessionId) const;
	APlayerController* GetSessionPlayerController(FGuid SessionId) const;
	const TMap<FName, FTerEventRoleBinding>& GetRoleBindings() const;
	void EnsureCinematicSkipTimeout(float ReturnFadeDuration);

	/** Sibling receivers call this after ready registration, so auto start does not wait for the retry timer. */
	void NotifyReceiverReady();

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

	/** Asynchronously scans compiled Script/SubDialogues and adds missing keys without replacing bindings. */
	UFUNCTION(CallInEditor, Category="Event Host", meta=(DisplayName="Add Missing Script Roles"))
	void AddMissingScriptRoles();

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Event Host")
	TSoftObjectPtr<UTerDialogueScriptDataAsset> Script;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Event Host")
	TMap<FName, FTerEventRoleBinding> RoleBindings;

	/** Requires exactly one World Progress component on the owning actor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Event Host")
	bool bRecordCompletion = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Event Host")
	bool bAutoStart = false;

private:
	bool HasHostAuthority() const;
	APlayerController* ResolvePlayer(AActor* StartingPlayer) const;
	void TryAutoStart();
	void StopOwnedSession();
	void UnbindSessionPlayer();
	void ShutdownHost();
	void HandleSessionPlayerDeath(FGameplayTag Tag, int32 Count);
	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);

	/** The engine broadcasts this before any component EndPlay, so the session stops while receivers are registered. */
	UFUNCTION()
	void HandleOwnerEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);

	UFUNCTION()
	void HandleProgressResolved(bool bCompleted);

	UFUNCTION()
	void HandleSessionFinished(ETerDialoguePlaybackState State, FText Error);

	UPROPERTY(Transient)
	TObjectPtr<UTerEventReceiverComponent> EventReceiver;

	UPROPERTY(Transient)
	TObjectPtr<UTerEventCinematicReceiverComponent> CinematicReceiver;

	/** Optional for existing hosts; required by TransitionArea / MovePlayer Scripts. */
	UPROPERTY(Transient)
	TObjectPtr<UTerEventTransitionReceiverComponent> TransitionReceiver;

	UPROPERTY(Transient)
	TObjectPtr<UTerEventUIReceiverComponent> UIReceiver;

	/** Optional; required by TrainingDemo Scripts (bundled by ATerTrainingEventHostActor). */
	UPROPERTY(Transient)
	TObjectPtr<UTerEventTrainingReceiverComponent> TrainingReceiver;

	UPROPERTY(Transient)
	TObjectPtr<UTerEventObjectiveReceiverComponent> ObjectiveReceiver;

	/** Set only when bRecordCompletion is enabled. */
	UPROPERTY(Transient)
	TObjectPtr<UTerWorldProgressComponent> WorldProgress;

	UPROPERTY(Transient)
	ETerEventHostState EventState = ETerEventHostState::NotStarted;

	UPROPERTY(Transient)
	TObjectPtr<UTerDialoguePlaybackSession> ActiveSession;

	UPROPERTY(Transient)
	TObjectPtr<UTerDialoguePlaybackPolicy> RuntimePolicy;

	TWeakObjectPtr<APlayerController> SessionPlayer;
	TWeakObjectPtr<UAbilitySystemComponent> SessionPlayerASC;
	FDelegateHandle SessionPlayerDeathHandle;

	FTimerHandle AutoStartTimer;
	FGameplayMessageListenerHandle ResetListener;
	bool bInitialized = false;
	bool bEndingPlay = false;
	bool bStoppingSession = false;
	bool bHandlingWorldReset = false;
	bool bAutoStartAttempted = false;
	bool bAutoStartStopped = false;

#if WITH_EDITOR
	void LoadRoleScanBatch(TArray<FSoftObjectPath> Paths, uint32 Generation);
	void FinishRoleScan();
	TSharedPtr<FStreamableHandle> RoleScanHandle;
	TSet<FSoftObjectPath> RoleScanVisited;
	FSoftObjectPath RoleScanRoot;
	uint32 RoleScanGeneration = 0;
	bool bRoleScanFailed = false;
#endif

#if WITH_EDITORONLY_DATA
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerDialogueScriptDataAsset>> RoleScanScripts;
#endif
};
