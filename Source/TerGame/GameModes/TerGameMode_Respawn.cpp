#include "GameModes/TerGameMode.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "GameModes/TerGameState.h"
#include "HAL/PlatformTime.h"
#include "Interaction/Action/TerInteractionAction_ActivateRestPoint.h"
#include "Interaction/Action/TerInteractionAction_Rest.h"
#include "Kismet/GameplayStatics.h"
#include "LoadingScreenManager.h"
#include "Misc/ScopeExit.h"
#include "Player/Abilities/TerGameplayAbility_Rest.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerRespawnTags.h"
#include "Save/TerSaveGameSubsystem.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "UI/Style/TerUIStyleSettings.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressSubsystem.h"
#include "World/Reset/TerWorldResetSubsystem.h"
#include "World/Rest/TerRestCatalog.h"
#include "World/Rest/TerRestCatalogSubsystem.h"
#include "World/Streaming/TerWorldStreamingSubsystem.h"

namespace TerGameMode_RespawnPrivate
{
	constexpr float DeathReturnToTitleFadeGraceSeconds = 2.0f;

	// Longer than WorldStreaming's own placement deadline (60s), so its error is reported first when it can be.
	constexpr double PlacementWaitSeconds = 75.0;

	// Report an authored approach that is unusually far from the catalog location used to prepare space.
	constexpr double PlacementDriftTolerance = 200.0;

#if !UE_BUILD_SHIPPING
	constexpr uint64 RespawnInputDebugKey = 0x5445525253504E49ULL;
#endif
}

bool ATerGameMode::IsPlayerTransitionPending() const
{
	return TransitionState != ETerPlayerTransitionState::Idle && TransitionState != ETerPlayerTransitionState::Failed;
}

const TCHAR* ATerGameMode::GetPlayerWorldStreamingWaitReason() const
{
	if (TransitionState == ETerPlayerTransitionState::WaitingForSeat && PlayerWorldStreamingWaitStartedAt != 0.0)
	{
		return UTerWorldStreamingSubsystem::PlayerWorldStreamingLoadingReason;
	}

	return nullptr;
}

bool ATerGameMode::CanStartPlayerLoad() const
{
	const ATerPlayerController* Controller = Cast<ATerPlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	return HasAuthority() && !bIsTitleWorld && !bTransitionFinishing && !IsPlayerTransitionPending()
		&& IsValid(Controller) && IsValid(Controller->GetPawn()) && Controller->IsLocalController()
		&& !Controller->IsLeaveGamePending() && !Controller->IsScreenFadeActive();
}

bool ATerGameMode::RequestPlayerRespawn(ATerPlayerController* Controller)
{
	if (bRespawnRequestInProgress)
	{
		return false;
	}
	ON_SCOPE_EXIT { UpdateRespawnInput(); };
	TGuardValue<bool> RequestGuard(bRespawnRequestInProgress, true);
	if (RespawnInputController == Controller)
	{
		CancelRespawnInput();
	}
	const UTerPlayerAbilitySystemComponent* ASC = IsValid(Controller)
		                                              ? Controller->GetTerAbilitySystemComponent()
		                                              : nullptr;
	const UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
	if (!HasAuthority() || !bGameplayRuntimeStarted || bIsTitleWorld || !ASC || !Controller->GetPawn()
		|| !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
		|| Controller->IsLeaveGamePending() || Controller->IsScreenFadeActive() || (Save && Save->IsRuntimeLoadPending()))
	{
		return false;
	}
	if (!BeginPlayerTransition(Controller, false))
	{
		return false;
	}
	bTransitionOwnsFade = Controller->RequestScreenFadeInternal(true, RespawnFadeOutDuration, true);
	if (!bTransitionOwnsFade)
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
	bTransitionOwnsFade = false;
	bTransitionFromLoad = bFromLoad;
	bTransitionInitialPlacement = bInitialWorldPreparation && !bFromLoad;
	bTransitionPreparesInitialWorld = bInitialWorldPreparation && !bInitialWorldPrepared;
	if (bTransitionPreparesInitialWorld)
	{
		bInitialPlacementStarted = true;
	}
	PlacementRestId.Invalidate();
	CatalogWaitDeadline = 0.0;
	bTransitionLoadApplied = false;
	bTransitionWorldRestoreFailed = false;
	ETerPlayerTransitionState InitialState = ETerPlayerTransitionState::FadingOut;
	if (bTransitionInitialPlacement)
	{
		InitialState = ETerPlayerTransitionState::Preparing;
	}
	else if (bFromLoad)
	{
		InitialState = ETerPlayerTransitionState::Loading;
	}
	TransitionState = InitialState;
	TransitionCoveredFrame = 0;
	Controller->SetTransitionInputBlocked(true);
	if (Serial != TransitionSerial || !IsValid(Controller) || !IsPlayerTransitionPending())
	{
		if (Serial == TransitionSerial && IsPlayerTransitionPending())
		{
			FinishPlayerTransition(false);
		}
		return false;
	}
	PlayerTransitionTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickPlayerTransition));
	SetPlayerTransitionState(InitialState);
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
	CancelRespawnInput();
	if (!Save || !Save->HoldRuntimeLoadPresentation(this))
	{
		return;
	}
	if (BeginPlayerTransition(Controller, true))
	{
		UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
		if (!bTransitionSpawnHeld) bTransitionSpawnHeld = Reset && Reset->BeginEnemySpawnHold(this);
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
}

void ATerGameMode::HandlePlayerLoadCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message)
{
	ON_SCOPE_EXIT { UpdateRespawnInput(); };
	if (Message.Result == ETerSaveOperationResult::Rejected || bIsTitleWorld)
	{
		return;
	}
	if (Message.Result != ETerSaveOperationResult::Success)
	{
		if (bInitialWorldPreparation) bSaveRuntimeFailureLatched = true;
		if (bTransitionFromLoad && IsPlayerTransitionPending())
		{
			FinishPlayerTransition(false);
		}
		if (bStartPhaseAfterLoad && GetWorld() && !GetWorld()->bIsTearingDown)
		{
			bStartPhaseAfterLoad = false;
			bSaveRuntimeFailureLatched = true;
			if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>()) Loading->SetLoadingFailure(TEXT("Initial save restoration failed."));
		}
		return;
	}
	if (bStartPhaseAfterLoad)
	{
		bStartPhaseAfterLoad = false;
		TryStartGameplayRuntime();
	}
}

bool ATerGameMode::ResolvePlayerStartLocation(ATerPlayerController* Controller, FTransform& OutTransform, bool bUsePlayerStart)
{
	PlacementRestId.Invalidate();
	if (!bUsePlayerStart)
	{
		const UTerWorldProgressSubsystem* Progress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>();
		const FTerWorldProgressRestPoint LastRest = Progress ? Progress->GetLastRestPoint() : FTerWorldProgressRestPoint();
		const UTerRestCatalogSubsystem* Catalog = GetGameInstance()->GetSubsystem<UTerRestCatalogSubsystem>();
		const FTerRestCatalogEntry* Entry = Catalog ? Catalog->FindRest(LastRest.Id) : nullptr;
		const FString CurrentMap = UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName());
		const TCHAR* FallbackReason = nullptr;
		if (!LastRest.Id.IsValid())
		{
			FallbackReason = TEXT("no rest record");
		}
		else if (!Entry)
		{
			FallbackReason = TEXT("GUID absent from the rest catalog");
		}
		else if (Entry->bMissingFromSource)
		{
			FallbackReason = TEXT("catalog entry is marked missing from source");
		}
		else if (Entry->Map.ToSoftObjectPath().GetLongPackageName() != CurrentMap)
		{
			FallbackReason = TEXT("catalog entry belongs to another persistent map");
		}
		else
		{
			PlacementRestId = LastRest.Id;
			OutTransform = FTransform(Entry->Location);
			return true;
		}
		UE_LOG(LogTer, Warning,
			TEXT("Player start: %s; rest '%s', current map '%s', catalog map '%s'. Using PlayerStart idle; stored rest record is unchanged."),
			FallbackReason, *LastRest.Id.ToString(), *CurrentMap,
			Entry ? *Entry->Map.ToSoftObjectPath().GetLongPackageName() : TEXT("<none>"));
	}
	if (AActor* Start = FindPlayerStart(Controller))
	{
		OutTransform = Start->GetActorTransform();
		return true;
	}
	return false;
}

bool ATerGameMode::ResolveTransitionRestPlacement(FTransform& OutTransform, AActor*& OutRestPoint,
	FTerRestPlacement& OutRestPlacement)
{
	OutTransform = PlacementTransform;
	OutRestPoint = nullptr;
	if (!PlacementRestId.IsValid())
	{
		return true;
	}

	const UTerWorldProgressSubsystem* Progress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>();
	AActor* RestPoint = Progress ? Progress->FindProgressActor(PlacementRestId) : nullptr;
	const ATerPlayerController* Controller = TransitionController.Get();
	ATerCharacter* Character = Controller ? Cast<ATerCharacter>(Controller->GetPawn()) : nullptr;
	UTerInteractionAction_Rest* Action = UTerInteractionAction_Rest::FindRestAction(Character, RestPoint, false);
	if (!IsValid(RestPoint) || !RestPoint->HasActorBegunPlay() || !IsValid(Action) || !IsValid(Character)
		|| !UTerInteractionAction_ActivateRestPoint::IsRestPointActive(RestPoint)
		|| !Action->ResolvePlacement(Character, RestPoint, true, OutRestPlacement))
	{
		UE_LOG(LogTer, Warning,
			TEXT("Player placement: rest '%s' could not resolve after Ready (actor=%s, begunPlay=%d, action=%s, character=%s). Retrying once at PlayerStart before moving; stored rest record is unchanged."),
			*PlacementRestId.ToString(), *GetNameSafe(RestPoint),
			IsValid(RestPoint) && RestPoint->HasActorBegunPlay(), *GetNameSafe(Action), *GetNameSafe(Character));
		return false;
	}

	OutRestPoint = RestPoint;
	OutTransform = OutRestPlacement.Approach;
	return true;
}

void ATerGameMode::BeginTransitionWorldRestore()
{
	UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
	UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>();
	WorldRestoreSerial = TransitionSerial;
	ExpectedWorldRestore.Invalidate();
	ATerPlayerController* Controller = TransitionController.Get();
	if (!Reset || !Streaming || !IsValid(Controller))
	{
		HandleTransitionWorldRestored(ExpectedWorldRestore, false, FText::FromString(TEXT("World restoration services are unavailable.")));
		return;
	}
	// Space polling uses world timers: release runtime-load/menu pause while still covered, before waiting.
	const uint32 Serial = TransitionSerial;
	Controller->PrepareForPlayerTransition();
	if (Serial != TransitionSerial || !IsPlayerTransitionPending())
	{
		return;
	}
	WorldRestoreHandle = Streaming->OnRestorationFinished.AddUObject(this, &ThisClass::HandleTransitionWorldRestored);
	if (!bTransitionSpawnHeld)
	{
		bTransitionSpawnHeld = Reset->BeginEnemySpawnHold(this);
	}
	if (!bTransitionSpawnHeld || !Reset->RequestWorldReset(
		bTransitionFromLoad ? ETerWorldResetReason::Load : ETerWorldResetReason::Respawn))
	{
		HandleTransitionWorldRestored(ExpectedWorldRestore, false, FText::FromString(TEXT("Could not begin covered world restoration.")));
	}
	else
	{
		ExpectedWorldRestore = Streaming->GetRestorationId();
	}
}

void ATerGameMode::HandleTransitionWorldRestored(FGuid RestorationId, bool bSuccess, FText Error)
{
	if (RestorationId != ExpectedWorldRestore || WorldRestoreSerial != TransitionSerial
		|| TransitionState != ETerPlayerTransitionState::WaitingForWorldRestore)
	{
		return;
	}
	if (UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>())
	{
		Streaming->OnRestorationFinished.Remove(WorldRestoreHandle);
	}
	WorldRestoreHandle.Reset();
	if (!bSuccess)
	{
		bTransitionWorldRestoreFailed = true;
		if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
		{
			Loading->SetLoadingFailure(Error.ToString());
		}
		FinishPlayerTransition(false);
		return;
	}
	const uint32 Serial = TransitionSerial;
	SetPlayerTransitionState(ETerPlayerTransitionState::Preparing);
	if (Serial != TransitionSerial || !IsPlayerTransitionPending())
	{
		return;
	}

	BeginTransitionPlacement();
}

void ATerGameMode::BeginTransitionPlacement(bool bUsePlayerStart)
{
	FString Reason;
	FString Error;
	if (!WaitForRestCatalog(Reason, Error))
	{
		if (!Error.IsEmpty())
		{
			if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
			{
				Loading->SetLoadingFailure(Error);
			}
			FinishPlayerTransition(false);
		}
		return;
	}

	const uint32 Serial = TransitionSerial;
	ATerPlayerController* Controller = TransitionController.Get();
	UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>();

	FTransform Transform;
	const bool bResolved = IsValid(Controller)
		&& Streaming
		&& ResolvePlayerStartLocation(Controller, Transform, bUsePlayerStart || bTransitionInitialPlacement);
	if (Serial != TransitionSerial || !IsPlayerTransitionPending())
	{
		return;
	}

	if (!bResolved)
	{
		if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
		{
			Loading->SetLoadingFailure(TEXT("Could not resolve the covered player placement destination."));
		}
		FinishPlayerTransition(false);
		return;
	}

	PlacementLocation = Transform.GetLocation();
	PlacementTransform = Transform;
	bPlacementAttempted = false;
	bPlacementCommitRejected = false;
	PlacementAttemptFrame = 0;
	PlacementWaitDeadline = FPlatformTime::Seconds() + TerGameMode_RespawnPrivate::PlacementWaitSeconds;

	FText PlacementError;
	PlacementRequestId = Streaming->BeginPlacement(this, Controller, PlacementLocation, PlacementError);
	if (PlacementRequestId.IsValid())
	{
		return;
	}

	if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
	{
		Loading->SetLoadingFailure(PlacementError.ToString());
	}
	FinishPlayerTransition(false);
}

bool ATerGameMode::TickTransitionPlacement()
{
	UTerWorldStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>();
	FText RequestError;
	const ETerWorldStreamingStatus Status = Streaming
		? Streaming->GetRequestStatus(PlacementRequestId, RequestError)
		: ETerWorldStreamingStatus::Cancelled;

	if (bPlacementAttempted)
	{
		const bool bRequestEnded = Status == ETerWorldStreamingStatus::Completed
			|| Status == ETerWorldStreamingStatus::Failed
			|| Status == ETerWorldStreamingStatus::Cancelled;

		// The camera follows the placed pawn on the next world tick. Volume evaluation goes back to the
		// engine only after that, or it would evaluate at the old viewpoint.
		if ((bRequestEnded || bPlacementCommitRejected) && GFrameCounter >= PlacementAttemptFrame + 2)
		{
			if (Status == ETerWorldStreamingStatus::Failed)
			{
				UE_LOG(LogTer, Warning,
					TEXT("Player placement: releasing the previous space failed (%s). The player stays at the validated destination."),
					*RequestError.ToString());
			}
			EndTransitionPlacement();
		}

		return true;
	}

	// The request has its own deadline, but it is polled on a world timer. This real-time cap also covers a world that stopped ticking.
	const bool bWaitExpired = FPlatformTime::Seconds() >= PlacementWaitDeadline;
	if (Status == ETerWorldStreamingStatus::Pending && !bWaitExpired)
	{
		return true;
	}

	if (Status != ETerWorldStreamingStatus::Ready)
	{
		FString Reason = TEXT("Player placement preparation was interrupted.");
		if (Status == ETerWorldStreamingStatus::Failed && !RequestError.IsEmpty())
		{
			Reason = RequestError.ToString();
		}
		else if (Status == ETerWorldStreamingStatus::Pending)
		{
			Reason = TEXT("Player placement preparation did not finish in time.");
		}

		if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
		{
			Loading->SetLoadingFailure(Reason);
		}
		FinishPlayerTransition(false);
		return false;
	}

	const uint32 Serial = TransitionSerial;
	FTransform Transform;
	AActor* RestPoint = nullptr;
	FTerRestPlacement RestPlacement;
	const bool bResolved = ResolveTransitionRestPlacement(Transform, RestPoint, RestPlacement);
	if (Serial != TransitionSerial || !IsPlayerTransitionPending())
	{
		return false;
	}
	if (!bResolved)
	{
		// No pawn has moved. Clearing the rest destination makes this a single PlayerStart retry.
		EndTransitionPlacement();
		if (Serial == TransitionSerial && IsPlayerTransitionPending())
		{
			BeginTransitionPlacement(true);
		}
		return Serial == TransitionSerial && IsPlayerTransitionPending();
	}

	// From here on the departure space is never restored: the pawn may already stand at the destination
	// even if the rest of the preparation fails.
	bPlacementAttempted = true;
	PlacementAttemptFrame = GFrameCounter;

	if (!PrepareTransitionPlayer(Transform, RestPoint, RestPlacement))
	{
		if (Serial == TransitionSerial && IsPlayerTransitionPending())
		{
			FinishPlayerTransition(false);
		}
		return false;
	}

	if (Serial != TransitionSerial || !IsPlayerTransitionPending())
	{
		return false;
	}

	bPlacementCommitRejected = !Streaming->CommitPlacement(this, PlacementRequestId);
	PlacementAttemptFrame = GFrameCounter;
	if (bPlacementCommitRejected)
	{
		UE_LOG(LogTer, Warning,
			TEXT("Player placement: commit was refused. The previous space stays loaded until the engine releases it."));
	}

	SetPlayerTransitionState(ETerPlayerTransitionState::WaitingForSeat);
	return Serial == TransitionSerial && IsPlayerTransitionPending();
}

void ATerGameMode::EndTransitionPlacement()
{
	if (!PlacementRequestId.IsValid())
	{
		return;
	}

	const FGuid RequestId = PlacementRequestId;
	const bool bPlayerPlaced = bPlacementAttempted;
	PlacementRequestId.Invalidate();
	bPlacementAttempted = false;
	bPlacementCommitRejected = false;
	PlacementAttemptFrame = 0;

	UTerWorldStreamingSubsystem* Streaming = GetWorld() ? GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>() : nullptr;
	if (Streaming)
	{
		Streaming->EndPlacement(this, RequestId, bPlayerPlaced);
	}
}

bool ATerGameMode::PrepareTransitionPlayer(FTransform Transform, AActor* RestPoint, const FTerRestPlacement& RestPlacement)
{
	const uint32 Serial = TransitionSerial;
	ATerPlayerController* Controller = TransitionController.Get();
	UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
	if (!Controller || !Reset)
	{
		return false;
	}
	if (!bTransitionSpawnHeld || !TransitionController.IsValid() || GetWorld()->bIsTearingDown || Serial != TransitionSerial)
	{
		return false;
	}
	const double PlacementDrift = FVector::Dist(Transform.GetLocation(), PlacementLocation);
	if (bPlacementAttempted && PlacementDrift > TerGameMode_RespawnPrivate::PlacementDriftTolerance)
	{
		// Space was prepared around the catalog actor location; placement still validates the actual approach/seat.
		UE_LOG(LogTer, Warning,
			TEXT("Player placement: start location moved %.0f cm from the prepared location %s to %s."),
			PlacementDrift, *PlacementLocation.ToString(), *Transform.GetLocation().ToString());
	}

	TransitionRestPoint = RestPoint;
	bTransitionWantsSeat = RestPoint != nullptr;
	Controller->PrepareForPlayerTransition();
	if (Serial != TransitionSerial || !IsValid(Controller))
	{
		return false;
	}
	const UTerPlayerAbilitySystemComponent* OldASC = Controller->GetTerAbilitySystemComponent();
	const bool bReplacePawn = (!bTransitionFromLoad && !bTransitionInitialPlacement) || !Controller->GetPawn()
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
	if (bTransitionFromLoad && !bReplacePawn)
	{
		if (!UTerGameplayAbility_Rest::PrepareForLoad(Character))
		{
			return false;
		}
	}
	if (Serial != TransitionSerial || !IsValid(Character))
	{
		return false;
	}
	FString PlacementError;
	if (!RestPoint)
	{
		if (!ValidateLoadingPlacement(Character, Transform, PlacementError))
		{
			if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
			{
				Loading->SetLoadingFailure(PlacementError);
			}
			return false;
		}
		Character->SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (Serial != TransitionSerial || !IsValid(Character) || !IsValid(Controller))
	{
		return false;
	}
	Controller->SetControlRotation(Transform.Rotator());
	Character->GetCharacterMovement()->SetDefaultMovementMode();
	if (bInitialWorldPreparation && !RestPoint)
	{
		HoldStartupPlayer(Character);
	}
	if (Serial != TransitionSerial || !IsValid(Character) || !IsValid(Controller))
	{
		return false;
	}
	if (bTransitionFromLoad && bReplacePawn)
	{
		// AttributeSets live on PlayerState, so a new pawn still has the old zero Health.
		// Refill only unsaved resources; retain loaded charges and effects/equipment state.
		ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetHealthAttribute(),
			ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxHealthAttribute()));
		ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetPoiseAttribute(),
			ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxPoiseAttribute()));
		ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(),
			ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()));
	}
	if (!bTransitionFromLoad && bReplacePawn && !PlayerState->RestoreForRestOrRespawn())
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
		UTerInteractionAction_Rest* Action = UTerInteractionAction_Rest::FindRestAction(Character, RestPoint);
		const bool bSeated = Action && UTerGameplayAbility_Rest::Start(Character, RestPoint, Action,
			ETerRestStartMode::SeatedPresentationHeld, &RestPlacement)
			&& UTerGameplayAbility_Rest::IsSeatedReady(Character);
		if (!bSeated || Serial != TransitionSerial || !IsValid(Character) || !IsPlayerTransitionPending())
		{
			return false;
		}
		// The rest session owns furniture collision ignores and has validated approach/seat before moving.
		// The old PlayerStart or departure cell need not be resident during an initial WP load.
		if (!ValidateLoadingPlacement(Character, Character->GetActorTransform(), PlacementError))
		{
			if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
			{
				Loading->SetLoadingFailure(PlacementError);
			}
			return false;
		}
	}
	return true;
}

bool ATerGameMode::TickPlayerTransition(float DeltaTime)
{
	if (const ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>(); Loading && !Loading->GetLoadingFailure().IsEmpty())
	{
		FinishPlayerTransition(false);
		return false;
	}
	const uint32 Serial = TransitionSerial;
	ATerPlayerController* Controller = TransitionController.Get();
	if (!IsPlayerTransitionPending() || !IsValid(Controller) || Controller->IsActorBeingDestroyed() || !GetWorld()
		|| GetWorld()->bIsTearingDown || Controller->GetWorld() != GetWorld()
		|| (TransitionPawn.IsValid() && Controller->GetPawn() != TransitionPawn.Get()))
	{
		if (bTransitionPreparesInitialWorld && bInitialWorldPrepared)
		{
			if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
			{
				Loading->SetLoadingFailure(TEXT("Initial player transition lost its world, controller, or expected pawn after world preparation."));
			}
		}
		FinishPlayerTransition(false);
		return false;
	}
	// Preparing waits for the placement space; a respawning player is still dead until the pawn is replaced.
	if (TransitionState != ETerPlayerTransitionState::Loading && TransitionState !=
		ETerPlayerTransitionState::FadingOut && TransitionState != ETerPlayerTransitionState::WaitingForWorldRestore
		&& TransitionState != ETerPlayerTransitionState::Preparing)
	{
		const UTerPlayerAbilitySystemComponent* ASC = Controller->GetTerAbilitySystemComponent();
		if (!ASC || ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
			|| (bTransitionWantsSeat && !TransitionRestPoint.IsValid()))
		{
			FinishPlayerTransition(false);
			return false;
		}
	}

	if (PlacementRequestId.IsValid() && !TickTransitionPlacement())
	{
		return false;
	}
	if (TransitionState == ETerPlayerTransitionState::Preparing && !PlacementRequestId.IsValid())
	{
		BeginTransitionPlacement();
		return Serial == TransitionSerial && IsPlayerTransitionPending();
	}

	if (TransitionState == ETerPlayerTransitionState::Loading)
	{
		if (!bTransitionLoadApplied)
		{
			return true;
		}
		bTransitionOwnsFade = Controller->RequestScreenFadeInternal(true, 0.0f);
		if (!bTransitionOwnsFade)
		{
			FinishPlayerTransition(false);
			return false;
		}
		SetPlayerTransitionState(ETerPlayerTransitionState::FadingOut);
		return true;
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
		SetPlayerTransitionState(ETerPlayerTransitionState::WaitingForWorldRestore);
		if (Serial == TransitionSerial && IsPlayerTransitionPending())
		{
			BeginTransitionWorldRestore();
		}
		return true;
	}
	if (TransitionState == ETerPlayerTransitionState::WaitingForSeat)
	{
		if (bTransitionWantsSeat && !
			UTerGameplayAbility_Rest::IsSeatedReady(Cast<ATerCharacter>(Controller->GetPawn())))
		{
			return true;
		}

		if (PlacementRequestId.IsValid() && GetWorld()->IsPartitionedWorld())
		{
			return true;
		}

		const TCHAR* TransitionKind = TEXT("Death respawn");
		if (bTransitionInitialPlacement)
		{
			TransitionKind = TEXT("First entry");
		}
		else if (bTransitionFromLoad)
		{
			TransitionKind = bTransitionPreparesInitialWorld ? TEXT("Continue") : TEXT("Runtime load");
		}

		const bool bPlayerStreamingReady = UTerWorldStreamingSubsystem::PollPlayerWorldStreaming(
			*Controller, PlayerWorldStreamingWaitStartedAt, TransitionKind);
		if (Serial != TransitionSerial || !IsPlayerTransitionPending())
		{
			return false;
		}
		if (!bPlayerStreamingReady)
		{
			return true;
		}
		PlayerWorldStreamingWaitStartedAt = 0.0;

		if (!bInitialWorldPreparation)
		{
			bTransitionSpawnHeld = false;
			GetWorld()->GetSubsystem<UTerWorldResetSubsystem>()->EndEnemySpawnHold(this, true);
		}
		if (ATerGameState* State = GetGameState<ATerGameState>()) State->GetExperienceManagerComponent()->PreparePresentationResources();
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
		else if (!bTransitionInitialPlacement)
		{
			if (!LoadedExperience || !LoadedExperience->bSupportsSaveRuntime)
			{
				UE_LOG(LogTer, Verbose, TEXT("Player respawn: skipping AutoSave; Experience does not support save runtime."));
			}
			else if (!Save || !Save->RequestAutoSave())
			{
				UE_LOG(LogTer, Warning, TEXT("Player respawn: AutoSave request failed; continuing presentation."));
			}
			SetPlayerTransitionState(ETerPlayerTransitionState::WaitingForLoadingScreen);
		}
		else
		{
			SetPlayerTransitionState(ETerPlayerTransitionState::WaitingForLoadingScreen);
		}
		return true;
	}
	if (TransitionState == ETerPlayerTransitionState::WaitingForLoadingScreen)
	{
		if (bTransitionWantsSeat && !
			UTerGameplayAbility_Rest::IsSeatedReady(Cast<ATerCharacter>(Controller->GetPawn())))
		{
			if (bTransitionPreparesInitialWorld && bInitialWorldPrepared)
			{
				if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
				{
					Loading->SetLoadingFailure(TEXT("Initial player transition lost its seated rest session after world preparation."));
				}
			}
			FinishPlayerTransition(false);
			return false;
		}
		const ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>();
		const UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
		if (PlacementRequestId.IsValid() || (Save && Save->IsRuntimeLoadPending())
			|| (Loading && Loading->GetLoadingScreenDisplayStatus()))
		{
			return true;
		}
		if (bTransitionInitialPlacement)
		{
			FinishPlayerTransition(true);
			return false;
		}
		Controller->PrepareForPlayerTransition();
		if (Serial != TransitionSerial || !IsValid(Controller))
		{
			return false;
		}
		if (!Controller->RequestScreenFadeInternal(false, RespawnFadeInDuration, !bTransitionFromLoad))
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
	ON_SCOPE_EXIT { UpdateRespawnInput(); };
	TGuardValue<bool> FinishingGuard(bTransitionFinishing, true);
	++TransitionSerial;
	PlayerWorldStreamingWaitStartedAt = 0.0;
	if (UTerWorldStreamingSubsystem* Streaming = GetWorld() ? GetWorld()->GetSubsystem<UTerWorldStreamingSubsystem>() : nullptr)
	{
		Streaming->OnRestorationFinished.Remove(WorldRestoreHandle);
	}
	WorldRestoreHandle.Reset();

	// A placement never outlives its player transition: the engine takes volume evaluation back here at the latest.
	EndTransitionPlacement();

	FTSTicker::GetCoreTicker().RemoveTicker(PlayerTransitionTicker);
	PlayerTransitionTicker.Reset();
	ATerPlayerController* Controller = TransitionController.Get();
	ATerCharacter* Character = Controller ? Cast<ATerCharacter>(Controller->GetPawn()) : nullptr;
	if (bSuccess && bTransitionWantsSeat)
	{
		bSuccess = UTerGameplayAbility_Rest::EnableExitInput(Character);
	}
	if (bTransitionPreparesInitialWorld)
	{
		bInitialPlacementSucceeded = bSuccess;
	}
	if (!bSuccess)
	{
		if (bInitialWorldPreparation || bTransitionPreparesInitialWorld)
		{
			bSaveRuntimeFailureLatched = true;
		}
		UE_LOG(LogTer, Warning,
		       TEXT(
			       "Player transition cancelled/failed. Pending enemies resume only with a living avatar and valid world/controller."
		       ));
		UTerGameplayAbility_Rest::AbortForCharacter(Character);
	}
	if (UTerSaveGameSubsystem* Save = GetGameInstance()
		                                  ? GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>()
		                                  : nullptr)
	{
		Save->CompleteRuntimeLoadPresentation(this, bSuccess);
	}
	if (bTransitionSpawnHeld && !bInitialWorldPreparation)
	{
		bTransitionSpawnHeld = false;
		const UTerPlayerCombatComponent* Combat = Character
			                                          ? Character->FindComponentByClass<UTerPlayerCombatComponent>()
			                                          : nullptr;
		if (UTerWorldResetSubsystem* Reset = GetWorld() ? GetWorld()->GetSubsystem<UTerWorldResetSubsystem>() : nullptr)
		{
			const ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>();
			Reset->EndEnemySpawnHold(this, (!Loading || Loading->GetLoadingFailure().IsEmpty()) && IsValid(Character) && Combat && !Combat->IsDead()
			                         && !GetWorld()->bIsTearingDown && IsValid(Controller) && !Controller->
			                         IsActorBeingDestroyed());
		}
	}
	if (Controller)
	{
		if (bTransitionOwnsFade)
		{
			Controller->CancelScreenFadeInternal();
		}
		Controller->SetTransitionInputBlocked(bTransitionWorldRestoreFailed);
	}
	bTransitionOwnsFade = false;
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
		if (RespawnInputController == Controller)
		{
			bRespawnInputPawnChanged = true;
			CancelRespawnInput();
		}
		CancelPlayerTransition(Controller);
	}
}

void ATerGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bRespawnInputShuttingDown = true;
	GetWorldTimerManager().ClearTimer(InLevelGameplayPreparationTimer);
	InLevelGameplayReady.Unbind();
	if (ULoadingScreenManager* Loading = UGameInstance::GetSubsystem<ULoadingScreenManager>(GetGameInstance()))
		Loading->OnLoadingScreenVisibilityChangedDelegate().Remove(LoadingVisibilityHandle);
	
	if (bInitialWorldPreparation && bTransitionSpawnHeld)
	{
		GetWorld()->GetSubsystem<UTerWorldResetSubsystem>()->EndEnemySpawnHold(this, false);
		bTransitionSpawnHeld = false;
	}
	UnregisterRespawnInput();
	if (IsPlayerTransitionPending())
	{
		FinishPlayerTransition(false);
	}
	if (UTerSaveGameSubsystem* Save = GetGameInstance()
		                                  ? GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>()
		                                  : nullptr)
	{
		Save->OnRuntimeLoadStarted.Remove(LoadStartedHandle);
		Save->OnPendingLoadFailed.RemoveDynamic(this, &ThisClass::HandlePendingLoadFailed);
		Save->OnSaveSectionsApplied.Remove(SectionsAppliedHandle);
		if (Save->CanStartRuntimeLoad.IsBoundToObject(this))
		{
			Save->CanStartRuntimeLoad.Unbind();
		}
	}
	PlayerLoadListener.Unregister();
	Super::EndPlay(EndPlayReason);
}

void ATerGameMode::RegisterRespawnInput(ATerPlayerState* PlayerState)
{
	ATerPlayerController* Controller = PlayerState ? Cast<ATerPlayerController>(PlayerState->GetOwner()) : nullptr;
	UTerPlayerAbilitySystemComponent* ASC = PlayerState ? PlayerState->GetTerAbilitySystemComponent() : nullptr;
	if (!HasAuthority() || bIsTitleWorld || !IsValid(Controller) || !Controller->IsLocalController() || !ASC)
	{
		return;
	}
	if (RespawnInputController == Controller && RespawnInputASC == ASC)
	{
		return;
	}
	UnregisterRespawnInput();
	RespawnInputController = Controller;
	RespawnInputASC = ASC;
	RespawnInputDeadHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead,
		EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::HandleRespawnInputDeadChanged);
	Controller->OnEndPlay.AddDynamic(this, &ThisClass::HandleRespawnInputControllerEndPlay);
	UpdateRespawnInput();
}

void ATerGameMode::UnregisterRespawnInput()
{
	ATerPlayerController* Controller = RespawnInputController.Get();
	if (UTerPlayerAbilitySystemComponent* ASC = RespawnInputASC.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead,
			EGameplayTagEventType::NewOrRemoved).Remove(RespawnInputDeadHandle);
	}
	if (Controller)
	{
		Controller->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleRespawnInputControllerEndPlay);
	}
	RespawnInputDeadHandle.Reset();
	RespawnInputASC.Reset();
	bRespawnInputDelayElapsed = false;
	bRespawnInputPawnChanged = false;
	// Clear the ASC before publishing not-ready; teardown listeners cannot re-arm the wait.
	CancelRespawnInput();
	RespawnInputController.Reset();
}

void ATerGameMode::HandleRespawnInputControllerEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	UnregisterRespawnInput();
}

void ATerGameMode::CancelRespawnInput()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RespawnInputTimer);
	}
	ATerPlayerController* FadingController = DeathReturnToTitleController.Get();
	ClearDeathReturnToTitle();
	bDeathReturnToTitleFallback = false;
	SetRespawnInputReady(false);
	if (FadingController)
	{
		FadingController->CancelScreenFadeInternal();
	}
}

void ATerGameMode::HandleRespawnInputDeadChanged(FGameplayTag Tag, int32 Count)
{
	bRespawnInputDelayElapsed = false;
	bRespawnInputPawnChanged = false;
	CancelRespawnInput();
	if (Count > 0)
	{
		UpdateRespawnInput();
	}
}

void ATerGameMode::UpdateRespawnInput()
{
	UWorld* World = GetWorld();
	ATerPlayerController* Controller = RespawnInputController.Get();
	const UTerPlayerAbilitySystemComponent* ASC = RespawnInputASC.Get();
	if (!HasAuthority() || !bAutoRespawnEnabled || bRespawnInputShuttingDown || !bGameplayRuntimeStarted
		|| bIsTitleWorld || bSaveRuntimeFailureLatched || bRespawnInputPawnChanged
		|| !World || World->bIsTearingDown || !IsValid(Controller) || Controller->IsActorBeingDestroyed()
		|| Controller->GetWorld() != World || !IsValid(Controller->GetPawn()) || !ASC
		|| Controller->GetTerAbilitySystemComponent() != ASC
		|| !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		CancelRespawnInput();
		return;
	}
	if (bHandlingDeathReturnToTitle || DeathReturnToTitleController.IsValid())
	{
		SetRespawnInputReady(false);
		return;
	}
	if (!bRespawnInputDelayElapsed && !World->GetTimerManager().IsTimerActive(RespawnInputTimer))
	{
		if (!FMath::IsFinite(AutoRespawnDelay) || AutoRespawnDelay < 0.0f)
		{
			UE_LOG(LogTer, Warning, TEXT("Respawn input requires a finite nonnegative delay."));
			SetRespawnInputReady(false);
			return;
		}
		// World time: pauses with the game. Even zero waits until EnterDeath has returned.
		World->GetTimerManager().SetTimer(RespawnInputTimer, this, &ThisClass::HandleRespawnInputDelayElapsed,
			FMath::Max(AutoRespawnDelay, KINDA_SMALL_NUMBER), false);
	}
	const UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
	const bool bReady = bRespawnInputDelayElapsed && !bRespawnRequestInProgress
		&& !IsPlayerTransitionPending() && !bTransitionFinishing && !Controller->IsLeaveGamePending()
		&& !Controller->IsTransitionInputBlocked() && !(Save && Save->IsRuntimeLoadPending());
	if (bReady && GetDeathOutcome() == ETerDeathOutcome::ReturnToTitle && !bDeathReturnToTitleFallback)
	{
		BeginDeathReturnToTitle(Controller);
		return;
	}
	SetRespawnInputReady(bReady);
}

void ATerGameMode::SetDeathOutcome(ETerDeathOutcome NewOutcome)
{
	if (HasAuthority())
	{
		DeathOutcome = NewOutcome;
	}
}

ETerDeathOutcome ATerGameMode::GetDeathOutcome() const
{
	return DeathOutcome;
}

void ATerGameMode::BeginDeathReturnToTitle(ATerPlayerController* Controller)
{
	{
		TGuardValue<bool> HandlingGuard(bHandlingDeathReturnToTitle, true);
		SetRespawnInputReady(false);
		if (RespawnInputController != Controller || !bRespawnInputDelayElapsed || bRespawnInputPawnChanged
			|| IsPlayerTransitionPending() || Controller->IsLeaveGamePending())
		{
			return;
		}

		const TSoftObjectPtr<UWorld> TitleMap = UTerUIStyleSettings::Get().MainMenuMap;
		if (TitleMap.IsNull())
		{
			UE_LOG(LogTer, Warning, TEXT("Death return to title: MainMenuMap is missing. Enabling respawn input."));
		}
		else if (!Controller->RequestScreenFadeInternal(true, RespawnFadeOutDuration, true))
		{
			UE_LOG(LogTer, Warning, TEXT("Death return to title: screen fade was rejected. Enabling respawn input."));
		}
		else
		{
			// Deactivating the death screen can call back into the controller during fade setup.
			if (RespawnInputController != Controller || !bRespawnInputDelayElapsed || bRespawnInputPawnChanged)
			{
				Controller->CancelScreenFadeInternal();
				return;
			}

			DeathReturnToTitleController = Controller;
			DeathReturnToTitleMap = TitleMap;
			if (UGameplayMessageSubsystem::HasInstance(this))
			{
				DeathReturnToTitleFadeListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
					TerRespawnTags::Message_ScreenFade_Completed, this, &ThisClass::HandleDeathReturnToTitleFade);
			}

			// Use the authored death fade duration and the same real-time clock as the screen fade.
			DeathReturnToTitleTimeout = FTSTicker::GetCoreTicker().AddTicker(
				FTickerDelegate::CreateWeakLambda(this, [this](float)
				{
					DeathReturnToTitleTimeout.Reset();
					CompleteDeathReturnToTitle(nullptr);
					return false;
				}),
				Controller->ScreenFadeDuration + TerGameMode_RespawnPrivate::DeathReturnToTitleFadeGraceSeconds);
			return;
		}

		bDeathReturnToTitleFallback = true;
	}
	UpdateRespawnInput();
}

void ATerGameMode::HandleDeathReturnToTitleFade(FGameplayTag, const FTerScreenFadeMessage& Message)
{
	if (Message.PlayerController != DeathReturnToTitleController.Get())
	{
		return;
	}

	const TCHAR* FadeFailure = nullptr;
	if (Message.bCancelled)
	{
		FadeFailure = TEXT("screen fade was cancelled");
	}
	else if (!Message.bCovered)
	{
		FadeFailure = TEXT("screen fade completed without covering the screen");
	}
	CompleteDeathReturnToTitle(FadeFailure);
}

void ATerGameMode::CompleteDeathReturnToTitle(const TCHAR* FadeFailure)
{
	{
		TGuardValue<bool> HandlingGuard(bHandlingDeathReturnToTitle, true);
		ATerPlayerController* Controller = DeathReturnToTitleController.Get();
		const TSoftObjectPtr<UWorld> TitleMap = DeathReturnToTitleMap;
		ClearDeathReturnToTitle();
		if (!Controller)
		{
			return;
		}

		if (!FadeFailure)
		{
			if (Controller->RequestLeaveGame(ETerLeaveGameAction::ReturnToTitle, false, this, nullptr, TitleMap))
			{
				bDeathReturnToTitleFallback = false;
				return;
			}
			FadeFailure = TEXT("leave request was rejected");
		}

		UE_LOG(LogTer, Warning, TEXT("Death return to title: %s. Attempting respawn."), FadeFailure);
		bDeathReturnToTitleFallback = true;
		if (RequestPlayerRespawn(Controller))
		{
			return;
		}

		if (RespawnInputController != Controller || !bRespawnInputDelayElapsed || bRespawnInputPawnChanged)
		{
			return;
		}
		// RequestPlayerRespawn cancels the input state before validating the request.
		bDeathReturnToTitleFallback = true;
		Controller->CancelScreenFadeInternal();
		Controller->RefreshDeathPresentation();
	}
	UpdateRespawnInput();
}

void ATerGameMode::ClearDeathReturnToTitle()
{
	DeathReturnToTitleFadeListener.Unregister();
	FTSTicker::GetCoreTicker().RemoveTicker(DeathReturnToTitleTimeout);
	DeathReturnToTitleTimeout.Reset();
	DeathReturnToTitleController.Reset();
	DeathReturnToTitleMap.Reset();
}

void ATerGameMode::HandleRespawnInputDelayElapsed()
{
	bRespawnInputDelayElapsed = true;
	UpdateRespawnInput();
}

bool ATerGameMode::RequestPlayerRespawnFromInput(ATerPlayerController* Controller)
{
	// Inspect the existing wait first: early presses are never buffered or promoted to requests.
	if (!bRespawnInputReady || RespawnInputController != Controller)
	{
		return false;
	}
	UpdateRespawnInput();
	return bRespawnInputReady && RequestPlayerRespawn(Controller);
}

void ATerGameMode::SetRespawnInputReady(bool bReady)
{
	if (bRespawnInputReady == bReady)
	{
		return;
	}
	bRespawnInputReady = bReady;

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerRespawnInputReadyMessage Message;
		Message.PlayerController = RespawnInputController.Get();
		Message.bReady = bReady;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerRespawnTags::Message_Respawn_InputReady, Message);
	}
}
