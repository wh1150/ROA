#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Containers/Ticker.h"
#include "Interaction/TerRestTypes.h"
#include "TerGameplayAbility_Rest.generated.h"

class ATerCharacter;
class UAbilityTask_PlayMontageAndWait;
class UTerInteractionAction_Rest;
class UMotionWarpingComponent;

enum class ETerRestStartMode : uint8
{
	Interaction,
	SeatedPresentationOnly,
	SeatedWithRestProcessing,
	SeatedPresentationHeld,
	SeatedWithRestProcessingHeld
};

/** One authority-only rest session on the PlayerState ASC; automatically removed on end. */
UCLASS()
class TERGAME_API UTerGameplayAbility_Rest : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_Rest();
	static bool Start(ATerCharacter* Character, AActor* RestPoint, UTerInteractionAction_Rest* Action,
		ETerRestStartMode Mode, const FTerRestPlacement* Placement = nullptr);
	static bool ConsumeExitInput(ATerCharacter* Character, bool bFromRestMenuBack = false);
	static void AbortForCharacter(ATerCharacter* Character);
	static bool IsSeatedReady(ATerCharacter* Character);
	static bool EnableExitInput(ATerCharacter* Character);
	/** Clear transient actions/reactions before seating an existing living avatar after load. */
	static bool PrepareForLoad(ATerCharacter* Character);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Rest")
	void NotifyFogCovered();

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Rest")
	void NotifyFogRevealed();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	enum class EPhase : uint8
	{
		Approaching,
		Sitting,
		Covering, 
		Processing,
		Holding,
		Revealing,
		Waiting,
		Rising
	};
	static UTerGameplayAbility_Rest* FindActive(ATerCharacter* Character);
	bool IsSessionCurrent() const;
	void BeginSeatCollision();
	void ReleaseSeatCollision();
	void ConfigureMotionWarping();
	void ReleaseMotionWarping();
	bool TryExitSeat(bool bForcedCancellation = false);
	void Abort();
	void BeginCover();
	void TryProcessCoveredRest();
	void ContinueCoveredRest();
	bool TickPlayerWorldStreaming(float DeltaTime);
	void ClearPlayerWorldStreamingWait();
	void HandleWorldRestored(FGuid RestorationId, bool bSuccess, FText Error);
	bool RecordRestAndSave();
	void BeginReveal();
	void BeginRise();
	bool ProcessRest();
	void PlayMontage(UAnimMontage* Montage);
	void StopRestMontage(bool bStopAnimation = true);
	void BroadcastPresentation(ETerRestPresentationEvent Event, float Duration = 0.0f);
	void NotifyRestMenuReady();
	void HandleCoverTimeout();
	void HandleRevealTimeout();
	void TryFinishRise();
	void HandleInvalidState(FGameplayTag Tag, int32 Count);
	
	UFUNCTION()
	void HandleApproachFinished(bool bSucceeded);

	UFUNCTION()
	void HandleMontageCompleted();
	UFUNCTION()
	void HandleMontageInterrupted();
	UFUNCTION()
	void HandleDamaged(FGameplayEventData Payload);
	UFUNCTION()
	void HandleActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason);

	UPROPERTY(Transient)
	TObjectPtr<UTerInteractionAction_Rest> RestAction;
	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> PlayingMontage;

	TWeakObjectPtr<ATerCharacter> RestCharacter;
	TWeakObjectPtr<AActor> RestPoint;
	TWeakObjectPtr<UAbilitySystemComponent> RestASC;
	TWeakObjectPtr<UWorld> RestWorld;
	TWeakObjectPtr<UMotionWarpingComponent> RestMotionWarping;
	TArray<TWeakObjectPtr<AActor>> AddedCollisionIgnores;
	FTerRestPlacement RestPlacement;
	FTransform LastSafeTransform = FTransform::Identity;
	FTransform ExitTransform = FTransform::Identity;
	bool bCreatedMotionWarping = false;
	bool bSeatCollisionActive = false;
	FDelegateHandle DeadHandle;
	FDelegateHandle WorldRestoreHandle;
	FGuid ExpectedWorldRestore;
	bool bWaitingForWorldRestore = false;
	FDelegateHandle ReactingHandle;
	FTimerHandle MontageTimer;
	FTimerHandle FogTimer;
	FTSTicker::FDelegateHandle PlayerWorldStreamingTicker;
	double PlayerWorldStreamingWaitStartedAt = 0.0;
	EPhase Phase = EPhase::Sitting;
	uint8 PreviousMovementMode = 0;
	uint8 PreviousCustomMode = 0;
	bool bPreviousControllerYaw = false;
	bool bMovementLocked = false;
	bool bSeatedStart = false;
	bool bExitInputEnabled = true;
	bool bProcessRest = false;
	bool bProcessedRest = false;
	bool bFogActive = false;
	bool bFogRevealed = false;
	bool bFogCovered = false;
	bool bStandFinished = false;
	bool bRestStartedSent = false;
	bool bEnding = false;
};
