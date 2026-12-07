#include "Cinematic/TerTitleSequenceDirector.h"
#include "GameModes/TerGameMode.h"

#include "CineCameraActor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "GameModes/TerGameState.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"
#include "MovieSceneTimeHelpers.h"
#include "Player/TerPlayerController.h"
#include "Save/TerSaveGameSubsystem.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "UI/FrontEnd/TerMainMenuWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUIActivatableWidget.h"
#include "UI/TerUITagList.h"

namespace TerTitleSequenceDirectorPrivate
{
	/** Seconds between checks for the Experience UI policy before the menu can be pushed. */
	constexpr float MenuPushRetryInterval = 0.1f;

	int32 ToDisplayFrame(const UMovieScene& MovieScene, FFrameNumber TickFrame)
	{
		return ConvertFrameTime(TickFrame, MovieScene.GetTickResolution(), MovieScene.GetDisplayRate()).FloorToFrame().Value;
	}

	ACineCameraActor* FindBoundCamera(ULevelSequence& Sequence, ULevelSequencePlayer& SequencePlayer)
	{
		UMovieScene* MovieScene = Sequence.GetMovieScene();
		TArray<FGuid> Bindings;
		for (int32 Index = 0; Index < MovieScene->GetPossessableCount(); ++Index)
		{
			Bindings.Add(MovieScene->GetPossessable(Index).GetGuid());
		}
		for (int32 Index = 0; Index < MovieScene->GetSpawnableCount(); ++Index)
		{
			Bindings.Add(MovieScene->GetSpawnable(Index).GetGuid());
		}
		for (const FGuid& Guid : Bindings)
		{
			for (UObject* Object : SequencePlayer.GetBoundObjects(UE::MovieScene::FRelativeObjectBindingID(Guid)))
			{
				if (ACineCameraActor* Camera = Cast<ACineCameraActor>(Object))
				{
					return Camera;
				}
			}
		}
		return nullptr;
	}
}

ATerTitleSequenceDirector::ATerTitleSequenceDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void ATerTitleSequenceDirector::BeginPlay()
{
	Super::BeginPlay();

	const UTerSaveGameSubsystem* Save = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	if (Save && (Save->HasPendingLoadForNextRuntime() || Save->IsRuntimeLoadPending()))
	{
		// A loaded game skips the title; nothing should keep the title assets referenced.
		Destroy();
		return;
	}
	Player = Cast<ATerPlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	const UMovieScene* MovieScene = MenuSequence ? MenuSequence->GetMovieScene() : nullptr;
	const int32 MarkerIndex = MovieScene ? MovieScene->FindMarkedFrameByLabel(TransitionMarker) : INDEX_NONE;
	EventHost = UTerEventHostComponent::FindHostComponent(GameStartEventHost);
	if (!Player.IsValid() || !Player->IsLocalController() || !EventHost.IsValid() || !MenuWidgetClass || MarkerIndex == INDEX_NONE)
	{
		UE_LOG(LogTer, Warning, TEXT("%s: needs a local Ter player, MenuSequence with marker '%s', MenuWidgetClass and a GameStartEventHost with an Event Host."),
			*GetName(), *TransitionMarker);
		return;
	}
	TransitionFrame = TerTitleSequenceDirectorPrivate::ToDisplayFrame(*MovieScene, MovieScene->GetMarkedFrames()[MarkerIndex].FrameNumber);
	EndFrame = TerTitleSequenceDirectorPrivate::ToDisplayFrame(*MovieScene, UE::MovieScene::DiscreteExclusiveUpper(MovieScene->GetPlaybackRange()));
	MenuStartFrame = TerTitleSequenceDirectorPrivate::ToDisplayFrame(*MovieScene, UE::MovieScene::DiscreteInclusiveLower(MovieScene->GetPlaybackRange()));

	RequestId = FGuid::NewGuid();
	Phase = EPhase::Menu;
	Player->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	SetPawnHidden(Player->GetPawn(), true);
	Player->SetIgnoreMoveInput(true);
	Player->SetIgnoreLookInput(true);
	bInputIgnored = true;
	SetHUDSuppressed(true);

	SequenceActor = PlaySequence(MenuSequence);
	ULevelSequencePlayer* SequencePlayer = SequenceActor ? SequenceActor->GetSequencePlayer() : nullptr;
	if (!SequencePlayer)
	{
		Shutdown();
		return;
	}
	SequencePlayer->SetFrameRange(MenuStartFrame, TransitionFrame - MenuStartFrame);
	SequencePlayer->PlayLooping(-1);
	ViewMenuCamera(true);

	if (ATerGameMode* Mode = GetWorld()->GetAuthGameMode<ATerGameMode>())
	{
		bWaitForGameplayPreparation = Mode->RegisterInLevelTitle(this);
	}

	StartListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FGameplayTagContainer>(
		TerFrontEndTags::StartInCurrentLevel, this, &ThisClass::HandleStart);
	// The UI action may rebuild the root layout while it activates; push only after the Experience finished loading.
	const ATerGameState* GameState = GetWorld()->GetGameState<ATerGameState>();
	if (UTerExperienceManagerComponent* Experience = GameState ? GameState->GetExperienceManagerComponent() : nullptr)
	{
		Experience->CallOrRegister_OnExperienceLoaded_LowPriority(
			FOnTerExperienceLoaded::FDelegate::CreateUObject(this, &ThisClass::HandleExperienceLoaded));
	}
	else
	{
		TryPushMenu();
	}
}

void ATerTitleSequenceDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Shutdown();
	Super::EndPlay(EndPlayReason);
}

void ATerTitleSequenceDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	ATerPlayerController* PC = Player.Get();
	if (!PC)
	{
		return;
	}
	const bool bPawnView = PC->GetViewTarget() == PC->GetPawn();
	if (Phase == EPhase::EventStarting && PC->HasCinematicOwner() && !bPawnView)
	{
		// The receiver's sequence has taken the camera (its first shot starts at zero gain).
		Phase = EPhase::EventCinematic;
		ClearStartFade();
	}
	else if (Phase == EPhase::EventCinematic && bPawnView)
	{
		// The receiver returned the camera under its black return fade, after the end or a skip; reveal the pawn now.
		// The event host finishes its session on its own.
		Finish();
	}
}

void ATerTitleSequenceDirector::ViewMenuCamera(bool bRetryNextTick)
{
	ULevelSequencePlayer* SequencePlayer = SequenceActor ? SequenceActor->GetSequencePlayer() : nullptr;
	ATerPlayerController* PC = Player.Get();
	if (Phase != EPhase::Menu || !SequencePlayer || !PC)
	{
		return;
	}
	if (ACineCameraActor* Camera = TerTitleSequenceDirectorPrivate::FindBoundCamera(*MenuSequence, *SequencePlayer))
	{
		PC->SetViewTarget(Camera);
	}
	else if (bRetryNextTick)
	{
		// A spawnable camera exists only after the first evaluation.
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::ViewMenuCamera, false));
	}
	else
	{
		UE_LOG(LogTer, Warning, TEXT("%s: MenuSequence has no bound CineCameraActor."), *GetName());
	}
}

void ATerTitleSequenceDirector::HandleExperienceLoaded(const UTerExperienceDefinition* Experience)
{
	TryPushMenu();
}

void ATerTitleSequenceDirector::TryPushMenu()
{
	ATerPlayerController* PC = Player.Get();
	UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (Phase != EPhase::Menu || !PC || !Manager)
	{
		return;
	}
	ULocalPlayer* LocalPlayer = PC->GetLocalPlayer();
	if (!Manager->IsPolicyInitializedForPlayer(LocalPlayer))
	{
		// Without an Experience manager the policy is not tied to a load event; wait until it has this player's root layout.
		GetWorldTimerManager().SetTimer(MenuPushTimer, this, &ThisClass::TryPushMenu,
			TerTitleSequenceDirectorPrivate::MenuPushRetryInterval, false);
		return;
	}
	MenuWidget = Manager->PushWidgetForPlayer(LocalPlayer, UITags::UI_Layer_Menu, MenuWidgetClass);
	if (!MenuWidget.IsValid())
	{
		UE_LOG(LogTer, Warning, TEXT("%s: could not push %s to the Menu layer."), *GetName(), *GetNameSafe(MenuWidgetClass));
	}
}

void ATerTitleSequenceDirector::HandleStart(FGameplayTag Channel, const FGameplayTagContainer& Payload)
{
	ATerPlayerController* PC = Player.Get();
	if (Phase != EPhase::Menu || !PC)
	{
		return;
	}
	Phase = EPhase::FadingOut;
	MenuWidget.Reset();
	// The menu deactivates itself on Start; the cinematic owner blocks gameplay input until the game start event takes over.
	bOwnsCinematic = PC->TryAcquireCinematic(this, RequestId, RequestId,
		FTerCanSkipCinematic::CreateLambda([] { return false; }),
		FTerRequestCinematicSkip::CreateLambda([] { return false; }));
	if (bOwnsCinematic)
	{
		PC->SetCinematicInputActive(this, RequestId, true);
	}
	bOwnsScreenFade = StartFadeDuration > 0.0f && PC->RequestScreenFade(true, StartFadeDuration);
	if (bOwnsScreenFade)
	{
		GetWorldTimerManager().SetTimer(PhaseTimer, this, &ThisClass::BeginTransition, StartFadeDuration, false);
		return;
	}
	BeginTransition();
}

void ATerTitleSequenceDirector::BeginTransition()
{
	ULevelSequencePlayer* SequencePlayer = SequenceActor ? SequenceActor->GetSequencePlayer() : nullptr;
	if (Phase != EPhase::FadingOut || !SequencePlayer)
	{
		return;
	}
	Phase = EPhase::Transition;
	SequencePlayer->Pause();
	SequencePlayer->SetFrameRange(TransitionFrame, EndFrame - TransitionFrame);
	SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime(TransitionFrame), EUpdatePositionMethod::Jump));
	// Under the black cover the transition section moves the camera to the prologue's first shot at zero gain.
	SequencePlayer->PlayLooping(0);
}

void ATerTitleSequenceDirector::HandleSequenceFinished()
{
	if (Phase == EPhase::Transition)
	{
		// Leave Sequencer's callback before stopping its player.
		GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::BeginGameStart);
	}
}

void ATerTitleSequenceDirector::BeginGameStart()
{
	if (Phase != EPhase::Transition || !Player.IsValid())
	{
		return;
	}

	Phase = EPhase::PreparingGame;
	if (!bWaitForGameplayPreparation)
	{
		StartGameEvent();
		return;
	}

	ATerGameMode* Mode = GetWorld()->GetAuthGameMode<ATerGameMode>();
	if (Mode && Mode->RequestInLevelNewGame(this, FSimpleDelegate::CreateUObject(this, &ThisClass::StartGameEvent)))
	{
		return;
	}

	UE_LOG(LogTer, Warning, TEXT("%s: the game mode rejected the in-level start request."), *GetName());
	ReleaseOwnedCinematic();
	ClearStartFade();
	Phase = EPhase::Menu;
	if (ULevelSequencePlayer* SequencePlayer = SequenceActor ? SequenceActor->GetSequencePlayer() : nullptr)
	{
		SequencePlayer->SetFrameRange(MenuStartFrame, TransitionFrame - MenuStartFrame);
		SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime(MenuStartFrame), EUpdatePositionMethod::Jump));
		SequencePlayer->PlayLooping(-1);
		ViewMenuCamera(true);
	}
	TryPushMenu();
}

void ATerTitleSequenceDirector::StartGameEvent()
{
	ATerPlayerController* PC = Player.Get();
	if (Phase != EPhase::PreparingGame || !PC)
	{
		return;
	}

	UTerEventHostComponent* Host = EventHost.Get();
	Phase = EPhase::EventStarting;
	// The start fade keeps covering the screen (and blocking input) until the event's sequence takes the camera.
	StopSequence(SequenceActor);
	if (APawn* Pawn = PC->GetPawn())
	{
		PC->SetViewTarget(Pawn);
	}
	// The PlayCinematic receiver acquires the cinematic with its own skip.
	ReleaseOwnedCinematic();

#if WITH_EDITOR && WITH_EDITORONLY_DATA && !UE_BUILD_SHIPPING
	if (GetWorld()->WorldType == EWorldType::PIE && !bPlayOpeningInPIE)
	{
		Finish();
		return;
	}
#endif

	if (Host)
	{
		// Ends the title if the session stops before its sequence returns the camera.
		Host->OnSessionEnded.AddUniqueDynamic(this, &ThisClass::HandleEventEnded);
	}
	if (!Host || !Host->StartEvent(PC))
	{
		UE_LOG(LogTer, Warning, TEXT("%s: could not start the game start event on %s."), *GetName(), *GetNameSafe(GameStartEventHost));
		Finish();
		return;
	}
	if (Phase == EPhase::EventStarting)
	{
		SetActorTickEnabled(true);
	}
}

void ATerTitleSequenceDirector::HandleEventEnded(ETerEventSessionResult Result)
{
	if (Result != ETerEventSessionResult::Completed)
	{
		UE_LOG(LogTer, Warning, TEXT("%s: game start event ended without completing (%s)."), *GetName(), *UEnum::GetValueAsString(Result));
	}
	Finish();
}

void ATerTitleSequenceDirector::ReleaseOwnedCinematic()
{
	ATerPlayerController* PC = Player.Get();
	if (bOwnsCinematic && PC)
	{
		PC->SetCinematicInputActive(this, RequestId, false);
		PC->ReleaseCinematic(this, RequestId);
	}
	bOwnsCinematic = false;
}

void ATerTitleSequenceDirector::Finish()
{
	Shutdown();
	// Releasing the actor releases its sequence and widget references.
	Destroy();
}

void ATerTitleSequenceDirector::ClearStartFade()
{
	ATerPlayerController* PC = Player.Get();
	if (bOwnsScreenFade && PC)
	{
		PC->CancelScreenFade();
	}
	bOwnsScreenFade = false;
}

void ATerTitleSequenceDirector::Shutdown()
{
	SetActorTickEnabled(false);
	if (UTerEventHostComponent* Host = EventHost.Get())
	{
		Host->OnSessionEnded.RemoveDynamic(this, &ThisClass::HandleEventEnded);
	}
	ClearStartFade();
	ReleaseOwnedCinematic();
	GetWorldTimerManager().ClearTimer(MenuPushTimer);
	GetWorldTimerManager().ClearTimer(PhaseTimer);
	StartListener.Unregister();
	StopSequence(SequenceActor);
	if (UTerUIActivatableWidget* Widget = MenuWidget.Get())
	{
		if (UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr)
		{
			Manager->RemoveWidget(UITags::UI_Layer_Menu, Widget);
		}
	}
	MenuWidget.Reset();
	SetPawnHidden(HiddenPawn.Get(), false);
	SetHUDSuppressed(false);
	if (ATerPlayerController* PC = Player.Get())
	{
		PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		if (bInputIgnored)
		{
			PC->SetIgnoreMoveInput(false);
			PC->SetIgnoreLookInput(false);
		}
	}
	bInputIgnored = false;
	Phase = EPhase::Done;
}

void ATerTitleSequenceDirector::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	if (Phase != EPhase::Done)
	{
		SetPawnHidden(OldPawn, false);
		SetPawnHidden(NewPawn, true);
		// Possession points the view at the new pawn after BeginPlay already chose the menu camera.
		ViewMenuCamera(true);
	}
}

void ATerTitleSequenceDirector::SetPawnHidden(APawn* Pawn, bool bHide)
{
	if (!IsValid(Pawn) || (!bHide && HiddenPawn.Get() != Pawn))
	{
		return;
	}
	HiddenPawn = bHide ? Pawn : nullptr;
	Pawn->SetActorHiddenInGame(bHide);
	TArray<AActor*> Attached;
	Pawn->GetAttachedActors(Attached, true, true);
	for (AActor* Actor : Attached)
	{
		Actor->SetActorHiddenInGame(bHide);
	}
}

void ATerTitleSequenceDirector::SetHUDSuppressed(bool bSuppressed)
{
	if (bHUDSuppressed == bSuppressed)
	{
		return;
	}
	bHUDSuppressed = bSuppressed;
	if (UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(GetGameInstance()))
	{
		const FTerUIGameplayHUDSuppressionMessage Message = {GetWorld(), RequestId, bSuppressed};
		Messages->BroadcastMessage(TerUIMessageTags::GameplayHUDSuppression, Message);
	}
}

ALevelSequenceActor* ATerTitleSequenceDirector::PlaySequence(ULevelSequence* Sequence)
{
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bPauseAtEnd = true;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceRestoreState;
	ALevelSequenceActor* Actor = nullptr;
	ULevelSequencePlayer* SequencePlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(this, Sequence, Settings, Actor);
	if (!SequencePlayer || !Actor)
	{
		UE_LOG(LogTer, Warning, TEXT("%s: could not create a player for %s."), *GetName(), *GetNameSafe(Sequence));
		return nullptr;
	}
	SequencePlayer->OnFinished.AddDynamic(this, &ThisClass::HandleSequenceFinished);
	return Actor;
}

void ATerTitleSequenceDirector::StopSequence(TObjectPtr<ALevelSequenceActor>& Actor)
{
	ALevelSequenceActor* Stopping = Actor;
	Actor = nullptr;
	if (!IsValid(Stopping))
	{
		return;
	}
	if (ULevelSequencePlayer* SequencePlayer = Stopping->GetSequencePlayer())
	{
		SequencePlayer->OnFinished.Clear();
		SequencePlayer->Stop();
	}
	Stopping->Destroy();
}
