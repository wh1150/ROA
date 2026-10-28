#include "GameModes/TerGameMode.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Interaction/Action/TerInteractionAction_Rest.h"
#include "Kismet/GameplayStatics.h"
#include "LoadingScreenManager.h"
#include "Player/Abilities/TerGameplayAbility_Rest.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerRespawnTags.h"
#include "Save/TerSaveGameSubsystem.h"
#include "TerLogChannels.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressSubsystem.h"
#include "World/Reset/TerWorldResetSubsystem.h"

bool ATerGameMode::IsPlayerTransitionPending() const
{
	return TransitionState != ETerPlayerTransitionState::Idle && TransitionState != ETerPlayerTransitionState::Failed;
}

bool ATerGameMode::CanStartPlayerLoad() const
{
	const ATerPlayerController* Controller = Cast<ATerPlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	return HasAuthority() && !bIsTitleWorld && !bTransitionFinishing && !IsPlayerTransitionPending()
		&& IsValid(Controller) && IsValid(Controller->GetPawn()) && Controller->IsLocalController()
		&& !Controller->IsLeaveGamePending();
}

bool ATerGameMode::RequestPlayerRespawn(ATerPlayerController* Controller)
{
	const UTerPlayerAbilitySystemComponent* ASC = IsValid(Controller)
		                                              ? Controller->GetTerAbilitySystemComponent()
		                                              : nullptr;
	const UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
	if (!HasAuthority() || !bGameplayRuntimeStarted || bIsTitleWorld || !ASC || !Controller->GetPawn()
		|| !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
		|| Controller->IsLeaveGamePending() || (Save && Save->IsRuntimeLoadPending()))
	{
		return false;
	}
	if (!BeginPlayerTransition(Controller, false))
	{
		return false;
	}
	if (!Controller->RequestScreenFade(true, RespawnFadeOutDuration))
	{
		FinishPlayerTransition(false);
		return false;
	}
	return IsPlayerTransitionPending();
}

bool ATerGameMode::BeginPlayerTransition(ATerPlayerController* Controller, bool bFromLoad)
{
	if (IsPlayerTransitionPending() || bTransitionFinishing || !IsValid(Controller) || !Controller->IsLocalController()
		|| Controller->GetWorld() != GetWorld() || !GetWorld() || GetWorld()->bIsTearingDown
		|| !FMath::IsFinite(RespawnFadeOutDuration) || RespawnFadeOutDuration < 0.0f
		|| !FMath::IsFinite(RespawnFadeInDuration) || RespawnFadeInDuration < 0.0f)
	{
		return false;
	}
	TransitionController = Controller;
	TransitionPawn = Controller->GetPawn();
	TransitionRestPoint.Reset();
	const uint32 Serial = ++TransitionSerial;
	bTransitionWantsSeat = false;
	bTransitionFromLoad = bFromLoad;
	bTransitionLoadApplied = false;
	TransitionState = bFromLoad ? ETerPlayerTransitionState::Loading : ETerPlayerTransitionState::FadingOut;
	TransitionCoveredFrame = 0;
	TransitionDeadline = FPlatformTime::Seconds() + FMath::Max(
		10.0f, RespawnFadeOutDuration + RespawnFadeInDuration + 10.0f);
	Controller->SetTransitionInputBlocked(true);
	if (Serial != TransitionSerial || !IsValid(Controller) || !IsPlayerTransitionPending())
	{
		return false;
	}
	PlayerTransitionTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickPlayerTransition));
	SetPlayerTransitionState(bFromLoad ? ETerPlayerTransitionState::Loading : ETerPlayerTransitionState::FadingOut);
	return IsPlayerTransitionPending() && TransitionController == Controller;
}

void ATerGameMode::HandleRuntimeLoadStarted()
{
	if (bIsTitleWorld || !HasAuthority())
	{
		return;
	}
	ATerPlayerController* Controller = Cast<ATerPlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
	if (!Save || !Save->HoldRuntimeLoadPresentation(this))
	{
		return;
	}
	if (BeginPlayerTransition(Controller, true))
	{
		UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
		bTransitionSpawnHeld = Reset && Reset->BeginEnemySpawnHold(this);
		if (!bTransitionSpawnHeld)
		{
			FinishPlayerTransition(false);
		}
	}
	else
	{
		Save->CompleteRuntimeLoadPresentation(this, false);
	}
}

void ATerGameMode::HandleSaveSectionsApplied()
{
	if (!bTransitionFromLoad || TransitionState != ETerPlayerTransitionState::Loading || !TransitionController.
		IsValid())
	{
		return;
	}
	bTransitionLoadApplied = true;
	TransitionDeadline = FPlatformTime::Seconds() + FMath::Max(10.0f, RespawnFadeInDuration + 10.0f);
}

void ATerGameMode::HandlePlayerLoadCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message)
{
	if (Message.Result == ETerSaveOperationResult::Rejected || bIsTitleWorld)
	{
		return;
	}
	if (Message.Result != ETerSaveOperationResult::Success)
	{
		if (bTransitionFromLoad && IsPlayerTransitionPending())
		{
			FinishPlayerTransition(false);
		}
		if (bStartPhaseAfterLoad && GetWorld() && !GetWorld()->bIsTearingDown)
		{
			bStartPhaseAfterLoad = false;
			bSaveRuntimeFailureLatched = true;
			UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Ter/Map/L_MainMenu")), true);
		}
		return;
	}
	if (bStartPhaseAfterLoad)
	{
		bStartPhaseAfterLoad = false;
		StartGameplayPhase();
	}
}

bool ATerGameMode::ResolvePlayerStartLocation(ATerPlayerController* Controller, FTransform& OutTransform,
                                              AActor*& OutRestPoint)
{
	// Single policy extension point. Event/boss providers belong to the later event-system stage.
	OutRestPoint = nullptr;
	UTerWorldProgressSubsystem* Progress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>();
	const FTerWorldProgressRestPoint LastRest = Progress ? Progress->GetLastRestPoint() : FTerWorldProgressRestPoint();
	if (Progress && LastRest.Id.IsValid() && LastRest.MapPackage == Progress->GetCurrentMapPackage())
	{
		AActor* RestPoint = Progress->FindProgressActor(LastRest.Id);
		ATerCharacter* Character = Cast<ATerCharacter>(Controller->GetPawn());
		UTerInteractionAction_Rest* Action = UTerInteractionAction_Rest::FindRestAction(Character, RestPoint, false);
		if (IsValid(RestPoint) && RestPoint->HasActorBegunPlay() && IsValid(Action) && IsValid(Character))
		{
			OutRestPoint = RestPoint;
			OutTransform = Action->GetSeatTransform(Character, RestPoint);
			return true;
		}
	}
	UE_LOG(LogTer, Warning,
	       TEXT(
		       "Player start: last rest '%s' in map '%s' is unavailable in the current map; using PlayerStart idle. Stored rest record is unchanged."
	       ),
	       *LastRest.Id.ToString(), *LastRest.MapPackage);
	if (AActor* Start = FindPlayerStart(Controller))
	{
		OutTransform = Start->GetActorTransform();
		return true;
	}
	return false;
}

bool ATerGameMode::PrepareTransitionPlayer()
{
	const uint32 Serial = TransitionSerial;
	ATerPlayerController* Controller = TransitionController.Get();
	UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
	if (!Controller || !Reset)
	{
		return false;
	}
	if (!bTransitionSpawnHeld)
	{
		bTransitionSpawnHeld = Reset->BeginEnemySpawnHold(this);
	}
	if (!bTransitionSpawnHeld || !Reset->RequestWorldReset(
			bTransitionFromLoad ? ETerWorldResetReason::Load : ETerWorldResetReason::Respawn)
		|| !TransitionController.IsValid() || GetWorld()->bIsTearingDown || Serial != TransitionSerial)
	{
		return false;
	}
	FTransform Transform;
	AActor* RestPoint = nullptr;
	if (!ResolvePlayerStartLocation(Controller, Transform, RestPoint))
	{
		return false;
	}
	if (Serial != TransitionSerial || !IsValid(Controller))
	{
		return false;
	}
	TransitionRestPoint = RestPoint;
	bTransitionWantsSeat = RestPoint != nullptr;
	Controller->PrepareForPlayerTransition();
	if (Serial != TransitionSerial || !IsValid(Controller))
	{
		return false;
	}
	const UTerPlayerAbilitySystemComponent* OldASC = Controller->GetTerAbilitySystemComponent();
	const bool bReplacePawn = !bTransitionFromLoad || !Controller->GetPawn()
		|| (OldASC && OldASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead));
	if (bReplacePawn)
	{
		TGuardValue<bool> ReplacingGuard(bTransitionReplacingPawn, true);
		// Keep possession until Destroy so UnPossessed removes the old avatar's combat tags/subscriptions.
		if (APawn* OldPawn = Controller->GetPawn(); OldPawn && !OldPawn->Destroy())
		{
			return false;
		}
		RestartPlayerAtTransform(Controller, Transform);
	}
	if (Serial != TransitionSerial || !IsValid(Controller))
	{
		return false;
	}
	ATerCharacter* Character = Cast<ATerCharacter>(Controller->GetPawn());
	ATerPlayerState* PlayerState = Controller->GetPlayerState<ATerPlayerState>();
	UTerPlayerAbilitySystemComponent* ASC = Controller->GetTerAbilitySystemComponent();
	const UTerPlayerCombatComponent* Combat = Character
		                                          ? Character->FindComponentByClass<UTerPlayerCombatComponent>()
		                                          : nullptr;
	TransitionPawn = Character;
	if (!Character || !PlayerState || !ASC || ASC->GetAvatarActor() != Character || !Combat
		|| !Combat->IsInitializedWithAbilitySystem(ASC) || Combat->IsDead() || !IsPlayerTransitionPending())
	{
		return false;
	}
	UTerGameplayAbility_Rest::AbortForCharacter(Character);
	if (Serial != TransitionSerial || !IsValid(Character))
	{
		return false;
	}
	Character->SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
	if (Serial != TransitionSerial || !IsValid(Character) || !IsValid(Controller))
	{
		return false;
	}
	Controller->SetControlRotation(Transform.Rotator());
	Character->GetCharacterMovement()->SetDefaultMovementMode();
	if (Serial != TransitionSerial || !IsValid(Character) || !IsValid(Controller))
	{
		return false;
	}
	if (bReplacePawn && !PlayerState->RestoreForRestOrRespawn())
	{
		UE_LOG(LogTer, Warning,
		       TEXT("Player respawn: recovery reported partial failure; continuing with the initialized avatar."));
	}
	if (!IsValid(Character) || !TransitionController.IsValid() || Controller->GetPawn() != Character
		|| ASC->GetAvatarActor() != Character || Combat->IsDead() || !IsPlayerTransitionPending() || Serial !=
		TransitionSerial)
	{
		return false;
	}
	if (RestPoint)
	{
		return UTerInteractionAction_Rest::StartSeatedAtRestPoint(Character, RestPoint, false, true);
	}
	return true;
}

bool ATerGameMode::TickPlayerTransition(float DeltaTime)
{
	const uint32 Serial = TransitionSerial;
	ATerPlayerController* Controller = TransitionController.Get();
	if (!IsPlayerTransitionPending() || !IsValid(Controller) || Controller->IsActorBeingDestroyed() || !GetWorld()
		|| GetWorld()->bIsTearingDown || Controller->GetWorld() != GetWorld()
		|| (TransitionPawn.IsValid() && Controller->GetPawn() != TransitionPawn.Get()))
	{
		FinishPlayerTransition(false);
		return false;
	}
	if (TransitionState != ETerPlayerTransitionState::Loading && TransitionState !=
		ETerPlayerTransitionState::FadingOut)
	{
		const UTerPlayerAbilitySystemComponent* ASC = Controller->GetTerAbilitySystemComponent();
		if (!ASC || ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
			|| (bTransitionWantsSeat && !TransitionRestPoint.IsValid()))
		{
			FinishPlayerTransition(false);
			return false;
		}
	}
	if (TransitionState == ETerPlayerTransitionState::Loading)
	{
		if (!bTransitionLoadApplied)
		{
			return true;
		}
		if (!Controller->RequestScreenFade(true, 0.0f))
		{
			FinishPlayerTransition(false);
			return false;
		}
		SetPlayerTransitionState(ETerPlayerTransitionState::FadingOut);
		return true;
	}
	if (FPlatformTime::Seconds() > TransitionDeadline)
	{
		UE_LOG(LogTer, Error, TEXT("Player transition timed out waiting for avatar/presentation readiness."));
		FinishPlayerTransition(false);
		return false;
	}
	if (TransitionState == ETerPlayerTransitionState::FadingOut)
	{
		if (Controller->IsScreenFadeActive())
		{
			return true;
		}
		if (!Controller->IsScreenCovered())
		{
			FinishPlayerTransition(false);
			return false;
		}
		if (TransitionCoveredFrame == 0)
		{
			TransitionCoveredFrame = GFrameCounter;
			return true;
		}
		if (GFrameCounter <= TransitionCoveredFrame)
		{
			return true;
		}
		SetPlayerTransitionState(ETerPlayerTransitionState::Preparing);
		if (!IsPlayerTransitionPending() || Serial != TransitionSerial || !PrepareTransitionPlayer()
			|| Serial != TransitionSerial || !IsPlayerTransitionPending())
		{
			FinishPlayerTransition(false);
			return false;
		}
		SetPlayerTransitionState(ETerPlayerTransitionState::WaitingForSeat);
		return true;
	}
	if (TransitionState == ETerPlayerTransitionState::WaitingForSeat)
	{
		if (bTransitionWantsSeat && !
			UTerGameplayAbility_Rest::IsSeatedReady(Cast<ATerCharacter>(Controller->GetPawn())))
		{
			return true;
		}
		bTransitionSpawnHeld = false;
		GetWorld()->GetSubsystem<UTerWorldResetSubsystem>()->EndEnemySpawnHold(this, true);
		if (!IsPlayerTransitionPending() || !TransitionController.IsValid() || Serial != TransitionSerial)
		{
			return false;
		}
		UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
		if (bTransitionFromLoad)
		{
			if (!Save)
			{
				FinishPlayerTransition(false);
				return false;
			}
			Save->CompleteRuntimeLoadPresentation(this, true);
			SetPlayerTransitionState(ETerPlayerTransitionState::WaitingForLoadingScreen);
		}
		else
		{
			if (!Save || !Save->RequestAutoSave())
			{
				UE_LOG(LogTer, Warning, TEXT("Player respawn: AutoSave request failed; continuing presentation."));
			}
			SetPlayerTransitionState(ETerPlayerTransitionState::WaitingForLoadingScreen);
		}
		return true;
	}
	if (TransitionState == ETerPlayerTransitionState::WaitingForLoadingScreen)
	{
		if (bTransitionWantsSeat && !
			UTerGameplayAbility_Rest::IsSeatedReady(Cast<ATerCharacter>(Controller->GetPawn())))
		{
			FinishPlayerTransition(false);
			return false;
		}
		const ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>();
		const UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
		if ((Save && Save->IsRuntimeLoadPending()) || (Loading && Loading->GetLoadingScreenDisplayStatus()))
		{
			return true;
		}
		Controller->PrepareForPlayerTransition();
		if (Serial != TransitionSerial || !IsValid(Controller))
		{
			return false;
		}
		if (!Controller->RequestScreenFade(false, RespawnFadeInDuration))
		{
			FinishPlayerTransition(false);
			return false;
		}
		SetPlayerTransitionState(ETerPlayerTransitionState::FadingIn);
		return true;
	}
	if (TransitionState == ETerPlayerTransitionState::FadingIn && !Controller->IsScreenFadeActive())
	{
		FinishPlayerTransition(!Controller->IsScreenCovered());
		return false;
	}
	return true;
}

void ATerGameMode::SetPlayerTransitionState(ETerPlayerTransitionState State)
{
	TransitionState = State;
	FTerPlayerTransitionMessage Message;
	Message.PlayerController = TransitionController.Get();
	Message.State = State;
	Message.bFromLoad = bTransitionFromLoad;
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerRespawnTags::Message_Transition_StateChanged, Message);
	}
}

void ATerGameMode::FinishPlayerTransition(bool bSuccess)
{
	if (bTransitionFinishing || !IsPlayerTransitionPending())
	{
		return;
	}
	TGuardValue<bool> FinishingGuard(bTransitionFinishing, true);
	++TransitionSerial;
	FTSTicker::GetCoreTicker().RemoveTicker(PlayerTransitionTicker);
	PlayerTransitionTicker.Reset();
	ATerPlayerController* Controller = TransitionController.Get();
	ATerCharacter* Character = Controller ? Cast<ATerCharacter>(Controller->GetPawn()) : nullptr;
	if (bSuccess && bTransitionWantsSeat)
	{
		bSuccess = UTerGameplayAbility_Rest::EnableExitInput(Character);
	}
	if (!bSuccess)
	{
		UE_LOG(LogTer, Warning,
		       TEXT(
			       "Player transition cancelled/failed. Pending enemy creation is discarded if no living avatar remains."
		       ));
		UTerGameplayAbility_Rest::AbortForCharacter(Character);
	}
	if (UTerSaveGameSubsystem* Save = GetGameInstance()
		                                  ? GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>()
		                                  : nullptr)
	{
		Save->CompleteRuntimeLoadPresentation(this, bSuccess);
	}
	if (bTransitionSpawnHeld)
	{
		bTransitionSpawnHeld = false;
		const UTerPlayerCombatComponent* Combat = Character
			                                          ? Character->FindComponentByClass<UTerPlayerCombatComponent>()
			                                          : nullptr;
		if (UTerWorldResetSubsystem* Reset = GetWorld() ? GetWorld()->GetSubsystem<UTerWorldResetSubsystem>() : nullptr)
		{
			Reset->EndEnemySpawnHold(this, bTransitionFromLoad && IsValid(Character) && Combat && !Combat->IsDead()
			                         && !GetWorld()->bIsTearingDown && IsValid(Controller) && !Controller->
			                         IsActorBeingDestroyed());
		}
	}
	if (Controller)
	{
		Controller->CancelScreenFade();
		Controller->SetTransitionInputBlocked(false);
	}
	SetPlayerTransitionState(bSuccess ? ETerPlayerTransitionState::Idle : ETerPlayerTransitionState::Failed);
	TransitionController.Reset();
	TransitionPawn.Reset();
	TransitionRestPoint.Reset();
}

void ATerGameMode::CancelPlayerTransition(ATerPlayerController* Controller)
{
	if (TransitionController == Controller && IsPlayerTransitionPending())
	{
		FinishPlayerTransition(false);
	}
}

void ATerGameMode::NotifyTransitionPawnChanging(ATerPlayerController* Controller)
{
	if (!bTransitionReplacingPawn)
	{
		CancelPlayerTransition(Controller);
	}
}

void ATerGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsPlayerTransitionPending())
	{
		FinishPlayerTransition(false);
	}
	if (UTerSaveGameSubsystem* Save = GetGameInstance()
		                                  ? GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>()
		                                  : nullptr)
	{
		Save->OnRuntimeLoadStarted.Remove(LoadStartedHandle);
		Save->OnSaveSectionsApplied.Remove(SectionsAppliedHandle);
	}
	PlayerLoadListener.Unregister();
	Super::EndPlay(EndPlayReason);
}
