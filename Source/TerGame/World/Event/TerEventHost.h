#pragma once

#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"
#include "World/Event/TerEventRole.h"
#include "TerEventHost.generated.h"

class APlayerController;
class APawn;
class UAbilitySystemComponent;
class UTerDialoguePlaybackPolicy;
class UTerDialoguePlaybackSession;
class UTerDialogueScriptDataAsset;
class UTerEventReceiverComponent;
class UTerEventCinematicReceiverComponent;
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

/** Placed event lifetime and role bindings. Action resources belong to its receivers. */
UCLASS(Blueprintable)
class TERGAME_API ATerEventHost : public AActor
{
	GENERATED_BODY()

public:
	ATerEventHost();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Event Host")
	bool bRecordCompletion = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Event Host")
	bool bAutoStart = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Event Host")
	TObjectPtr<UTerWorldProgressComponent> WorldProgress;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Event Host")
	TObjectPtr<UTerEventReceiverComponent> EventReceiver;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Event Host")
	TObjectPtr<UTerEventCinematicReceiverComponent> CinematicReceiver;

private:
	APlayerController* ResolvePlayer(AActor* StartingPlayer) const;
	void TryAutoStart();
	void StopOwnedSession();
	void UnbindSessionPlayer();
	void HandleSessionPlayerDeath(FGameplayTag Tag, int32 Count);
	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);

	UFUNCTION()
	void HandleProgressResolved(bool bCompleted);

	UFUNCTION()
	void HandleSessionFinished(ETerDialoguePlaybackState State, FText Error);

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
