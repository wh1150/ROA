#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "World/Event/TerEventHostComponent.h"
#include "TerTitleSequenceDirector.generated.h"

class ALevelSequenceActor;
class APawn;
class ATerPlayerController;
class ULevelSequence;
class UTerExperienceDefinition;
class UTerUIActivatableWidget;

/**
 * Title flow inside a gameplay level, for a new game only (a pending save load skips it):
 * loops the menu sequence up to TransitionMarker behind the in-level main menu, and on StartInCurrentLevel fades to
 * black, plays the menu sequence from TransitionMarker to its end, then starts GameStartEventHost. Its Script plays the
 * game start cinematic through the Dialogue PlayCinematic receiver, which owns skip and the camera return. The pawn stays
 * hidden until that return. The actor destroys itself on that return, or when the event session ends first.
 */
UCLASS(meta=(DisplayName="Ter Title Sequence Director"))
class TERGAME_API ATerTitleSequenceDirector : public AActor
{
	GENERATED_BODY()

public:
	ATerTitleSequenceDirector();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** Ticks only while the game start event runs, to follow the receiver's camera. */
	virtual void Tick(float DeltaSeconds) override;

	/** Loops from its start to TransitionMarker while the menu is open. It has no camera cut track, so the director views its bound CineCameraActor. */
	UPROPERTY(EditAnywhere, Category="Title")
	TObjectPtr<ULevelSequence> MenuSequence;

	/** Marker label in MenuSequence: the loop ends here, and Start plays from here to the sequence end. */
	UPROPERTY(EditAnywhere, Category="Title")
	FString TransitionMarker = TEXT("Transition");

	/** Main menu pushed to the Menu layer; its Start must broadcast StartInCurrentLevel (bStartInCurrentLevel). */
	UPROPERTY(EditAnywhere, Category="Title")
	TSubclassOf<UTerUIActivatableWidget> MenuWidgetClass;

	/** Actor with an Event Host whose Script plays the game start cinematic (PlayCinematic); started after the transition. */
	UPROPERTY(EditInstanceOnly, Category="Title")
	TObjectPtr<AActor> GameStartEventHost;

	/** Fade to black after Start, before the transition section. */
	UPROPERTY(EditAnywhere, Category="Title", meta=(ClampMin="0"))
	float StartFadeDuration = 1.0f;

#if WITH_EDITORONLY_DATA
	/** Plays the new-game opening in PIE. Packaged games always play the opening. */
	UPROPERTY(EditInstanceOnly, Category="Title|Debug", meta=(DisplayName="Play Opening in PIE"))
	bool bPlayOpeningInPIE = true;
#endif

private:
	enum class EPhase : uint8 { None, Menu, FadingOut, Transition, PreparingGame, EventStarting, EventCinematic, Done };

	void HandleExperienceLoaded(const UTerExperienceDefinition* Experience);
	void ViewMenuCamera(bool bRetryNextTick);
	void TryPushMenu();
	void HandleStart(FGameplayTag Channel, const FGameplayTagContainer& Payload);
	void BeginTransition();
	void BeginGameStart();
	void StartGameEvent();
	void ClearStartFade();
	void ReleaseOwnedCinematic();
	/** Restores the player and releases everything this actor holds; idempotent. */
	void Shutdown();
	/** Shutdown, then destroy: the title runs once per level start. */
	void Finish();
	void SetPawnHidden(APawn* Pawn, bool bHide);
	void SetHUDSuppressed(bool bSuppressed);
	ALevelSequenceActor* PlaySequence(ULevelSequence* Sequence);
	static void StopSequence(TObjectPtr<ALevelSequenceActor>& Actor);

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	UFUNCTION()
	void HandleSequenceFinished();

	UFUNCTION()
	void HandleEventEnded(ETerEventSessionResult Result);

	EPhase Phase = EPhase::None;
	FGuid RequestId;
	int32 MenuStartFrame = 0;
	int32 TransitionFrame = 0;
	int32 EndFrame = 0;
	bool bInputIgnored = false;
	bool bHUDSuppressed = false;
	bool bOwnsCinematic = false;
	bool bOwnsScreenFade = false;
	bool bWaitForGameplayPreparation = false;

	TWeakObjectPtr<ATerPlayerController> Player;
	TWeakObjectPtr<APawn> HiddenPawn;
	TWeakObjectPtr<UTerUIActivatableWidget> MenuWidget;
	TWeakObjectPtr<UTerEventHostComponent> EventHost;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;

	FGameplayMessageListenerHandle StartListener;
	FTimerHandle MenuPushTimer;
	FTimerHandle PhaseTimer;
};
