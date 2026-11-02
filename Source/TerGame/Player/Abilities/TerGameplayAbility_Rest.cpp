#include "Player/Abilities/TerGameplayAbility_Rest.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/GameStateBase.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "Interaction/Action/TerInteractionAction_Rest.h"
#include "Interaction/TerInteractable.h"
#include "Player/Abilities/TerAbilityTask_InteractionApproach.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Save/TerSaveGameSubsystem.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressSubsystem.h"
#include "World/Reset/TerWorldResetSubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_Rest)

UTerGameplayAbility_Rest::UTerGameplayAbility_Rest()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	SetAssetTags(FGameplayTagContainer(TerPlayerTags::State_Action_Rest));
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_Rest);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Rest);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Portal);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Attack);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_ChargeInput);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Charge);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Guard);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_UseItem);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Attack);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_ChargeInput);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Charge);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Dash);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Guard);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_UseItem);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Interact);
}

bool UTerGameplayAbility_Rest::Start(ATerCharacter* Character, AActor* Target, UTerInteractionAction_Rest* Action, ETerRestStartMode Mode)
{
	UTerPlayerAbilitySystemComponent* ASC = IsValid(Character) ? Character->GetTerAbilitySystemComponent() : nullptr;
	const ATerPlayerController* Controller = IsValid(Character) ? Cast<ATerPlayerController>(Character->GetController()) : nullptr;
	if (!ASC || !Character->HasAuthority() || ASC->GetAvatarActor() != Character || !Controller || Controller->IsPauseMenuOpen()
		|| !IsValid(Target) || Target->GetWorld() != Character->GetWorld() || !IsValid(Action) || !Action->CanExecute(Character, Target))
	{
		return false;
	}
	if (Mode == ETerRestStartMode::Interaction && !Character->GetCharacterMovement()->IsMovingOnGround())
	{
		return false;
	}

	FGameplayEventData Request;
	Request.Instigator = Character;
	Request.Target = Target;
	Request.OptionalObject = Action;
	Request.EventMagnitude = static_cast<uint8>(Mode);
	FGameplayAbilitySpec Spec(StaticClass(), 1, INDEX_NONE, Action);
	return ASC->GiveAbilityAndActivateOnce(Spec, &Request).IsValid();
}

UTerGameplayAbility_Rest* UTerGameplayAbility_Rest::FindActive(ATerCharacter* Character)
{
	UTerPlayerAbilitySystemComponent* ASC = IsValid(Character) ? Character->GetTerAbilitySystemComponent() : nullptr;
	if (!ASC || !ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest))
	{
		return nullptr;
	}
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (Spec.IsActive())
		{
			UTerGameplayAbility_Rest* Rest = Cast<UTerGameplayAbility_Rest>(Spec.GetPrimaryInstance());
			if (Rest && !Rest->bEnding && Rest->RestCharacter.Get() == Character)
			{
				return Rest;
			}
		}
	}
	return nullptr;
}

bool UTerGameplayAbility_Rest::ConsumeExitInput(ATerCharacter* Character)
{
	if (UTerGameplayAbility_Rest* Rest = FindActive(Character))
	{
		const ATerPlayerController* Controller = Cast<ATerPlayerController>(Character->GetController());
		if (Rest->Phase == EPhase::Waiting && Rest->bExitInputEnabled
			&& (!Controller || !Controller->IsTransitionInputBlocked()))
		{
			Rest->BeginRise();
		}
		return true;
	}
	return false;
}

bool UTerGameplayAbility_Rest::IsSeatedReady(ATerCharacter* Character)
{
	const UTerGameplayAbility_Rest* Rest = FindActive(Character);
	return Rest && Rest->IsSessionCurrent() && Rest->bSeatedStart && Rest->Phase == EPhase::Waiting;
}

bool UTerGameplayAbility_Rest::EnableExitInput(ATerCharacter* Character)
{
	if (UTerGameplayAbility_Rest* Rest = FindActive(Character); Rest && IsSeatedReady(Character))
	{
		Rest->bExitInputEnabled = true;
		return true;
	}
	return false;
}

void UTerGameplayAbility_Rest::AbortForCharacter(ATerCharacter* Character)
{
	if (UTerGameplayAbility_Rest* Rest = FindActive(Character))
	{
		Rest->Abort();
	}
}

bool UTerGameplayAbility_Rest::PrepareForLoad(ATerCharacter* Character)
{
	UTerPlayerAbilitySystemComponent* ASC = IsValid(Character) ? Character->GetTerAbilitySystemComponent() : nullptr;
	if (!ASC || !Character->HasAuthority() || ASC->GetAvatarActor() != Character
		|| ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		return false;
	}
	ASC->ResetActionInput();
	// Some actions (e.g. Dash) own a blocker tag without an asset tag. Preserve only equipment passives.
	const FGameplayTagContainer PreservedAbilities(TerCombatGameplayTags::Ability_EquipmentPassive);
	ASC->CancelAbilities(nullptr, &PreservedAbilities);
	if (!IsValid(Character) || ASC->GetAvatarActor() != Character)
	{
		return false;
	}
	if (UTerPlayerCombatComponent* Combat = Character->FindComponentByClass<UTerPlayerCombatComponent>())
	{
		Combat->StopGuardReaction();
		if (!IsValid(Character) || ASC->GetAvatarActor() != Character)
		{
			return false;
		}
		Combat->FinishReaction();
	}
	if (!IsValid(Character) || ASC->GetAvatarActor() != Character
		|| ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		return false;
	}
	// Keep this aligned with Rest admission, excluding death and the separately aborted Rest session.
	FGameplayTagContainer CleanupTags = GetDefault<UTerGameplayAbility_Rest>()->ActivationBlockedTags;
	CleanupTags.RemoveTag(TerCombatGameplayTags::State_Dead);
	CleanupTags.RemoveTag(TerPlayerTags::State_Action_Rest);
	FGameplayTagContainer OwnedTags;
	ASC->GetOwnedGameplayTags(OwnedTags);
	CleanupTags.AppendTags(OwnedTags.Filter(CleanupTags));
	for (const FGameplayTag Tag : CleanupTags)
	{
		ASC->SetLooseGameplayTagCount(Tag, 0);
	}
	ASC->ResetActionInput();
	return IsValid(Character) && ASC->GetAvatarActor() == Character
		&& !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead);
}

bool UTerGameplayAbility_Rest::IsSessionCurrent() const
{
	const ATerCharacter* Character = RestCharacter.Get();
	const UAbilitySystemComponent* ASC = RestASC.Get();
	const UWorld* World = Character ? Character->GetWorld() : nullptr;
	return IsActive() && !bEnding && IsValid(Character) && IsValid(RestPoint.Get()) && IsValid(RestAction)
		&& World && !World->bIsTearingDown && ASC && ASC->GetAvatarActor() == Character
		&& Character->GetController() && !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead);
}

void UTerGameplayAbility_Rest::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	RestCharacter = Cast<ATerCharacter>(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr);
	RestWorld = RestCharacter.IsValid() ? RestCharacter->GetWorld() : nullptr;
	RestASC = GetAbilitySystemComponentFromActorInfo();
	RestPoint = TriggerEventData ? const_cast<AActor*>(TriggerEventData->Target.Get()) : nullptr;
	RestAction = TriggerEventData ? const_cast<UTerInteractionAction_Rest*>(Cast<UTerInteractionAction_Rest>(TriggerEventData->OptionalObject.Get())) : nullptr;
	const ETerRestStartMode Mode = TriggerEventData ? static_cast<ETerRestStartMode>(static_cast<uint8>(TriggerEventData->EventMagnitude)) : ETerRestStartMode::Interaction;
	bSeatedStart = Mode != ETerRestStartMode::Interaction;
	bExitInputEnabled = Mode != ETerRestStartMode::SeatedPresentationHeld && Mode != ETerRestStartMode::SeatedWithRestProcessingHeld;
	bProcessRest = Mode == ETerRestStartMode::Interaction || Mode == ETerRestStartMode::SeatedWithRestProcessing
		|| Mode == ETerRestStartMode::SeatedWithRestProcessingHeld;
	ATerCharacter* Character = RestCharacter.Get();
	const UTerWorldProgressComponent* Progress = RestPoint.IsValid() ? RestPoint->FindComponentByClass<UTerWorldProgressComponent>() : nullptr;
	if (!IsSessionCurrent() || !Character->HasAuthority() || !Progress || !Progress->IsProgressReady()
		|| (!bSeatedStart && !Character->GetCharacterMovement()->IsMovingOnGround())
		|| !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		Abort();
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}

	Character->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	RestPoint->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	UAbilitySystemComponent* ASC = RestASC.Get();
	DeadHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).AddUObject(this, &ThisClass::HandleInvalidState);
	ReactingHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).AddUObject(this, &ThisClass::HandleInvalidState);
	UAbilityTask_WaitGameplayEvent* DamageTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, TerPlayerEventTags::Damaged);
	DamageTask->EventReceived.AddDynamic(this, &ThisClass::HandleDamaged);
	DamageTask->ReadyForActivation();
	CastChecked<UTerPlayerAbilitySystemComponent>(ASC)->ResetActionInput();
	if (UTerLockOnComponent* LockOn = Character->FindComponentByClass<UTerLockOnComponent>())
	{
		LockOn->EndLockOn();
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}

	if (bSeatedStart)
	{
		HandleApproachFinished(true);
		return;
	}
	Phase = EPhase::Approaching;
	FTerInteractionOption Option;
	Option.Target = RestPoint.Get();
	Option.Action = RestAction;
	UTerAbilityTask_InteractionApproach* Task = UTerAbilityTask_InteractionApproach::Create(this, Option);
	Task->Finished.AddDynamic(this, &ThisClass::HandleApproachFinished);
	Task->ReadyForActivation();
}

void UTerGameplayAbility_Rest::HandleApproachFinished(bool bSucceeded)
{
	if (!IsActive() || bEnding) return;
	ATerCharacter* Character = RestCharacter.Get();
	if (!bSucceeded || !IsSessionCurrent()
		|| (!bSeatedStart && !ITerInteractable::Execute_CanInteract(RestPoint.Get(), Character)))
	{
		Abort();
		return;
	}
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	PreviousMovementMode = Movement->MovementMode;
	PreviousCustomMode = Movement->CustomMovementMode;
	bPreviousControllerYaw = Character->bUseControllerRotationYaw;
	bMovementLocked = true;
	Character->bUseControllerRotationYaw = false;
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	bRestStartedSent = true;
	// A listener may cancel synchronously. Deliver Started to all listeners before its matching Ended.
	IncrementListLock();
	BroadcastPresentation(ETerRestPresentationEvent::RestStarted);
	DecrementListLock();
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	if (bSeatedStart)
	{
		const FTransform Seat = RestAction->GetSeatTransform(Character, RestPoint.Get());
		Character->SetActorLocationAndRotation(Seat.GetLocation(), Seat.Rotator(), false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	if (bSeatedStart)
	{
		Phase = EPhase::Covering;
		bFogActive = true;
		PlayMontage(RestAction->GetSeatedLoopMontage());
		NotifyFogCovered();
	}
	else
	{
		Phase = EPhase::Sitting;
		BeginCover();
		if (IsSessionCurrent()) PlayMontage(RestAction->GetMontage());
	}
}

void UTerGameplayAbility_Rest::PlayMontage(UAnimMontage* Montage)
{
	// Keep the outgoing pose until Montage_Play crossfades using the incoming montage's blend-in.
	StopRestMontage(Montage == nullptr);
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	if (!Montage)
	{
		HandleMontageCompleted();
		return;
	}
	PlayingMontage = Montage;
	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None, Montage, 1.0f, NAME_None, true);
	MontageTask->OnCompleted.AddDynamic(this, &ThisClass::HandleMontageCompleted);
	if (Phase == EPhase::Sitting)
	{
		// Start the seated loop before the sit montage blends back to the base pose.
		MontageTask->OnBlendOut.AddDynamic(this, &ThisClass::HandleMontageCompleted);
	}
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	if (Phase == EPhase::Sitting || Phase == EPhase::Rising)
	{
		// Also handles an accidentally looping sit/stand montage or a missing end callback.
		GetWorld()->GetTimerManager().SetTimer(MontageTimer, this, &ThisClass::HandleMontageCompleted, FMath::Max(0.1f, Montage->GetPlayLength() + 0.5f));
	}
	MontageTask->ReadyForActivation();
}

void UTerGameplayAbility_Rest::StopRestMontage(bool bStopAnimation)
{
	if (UWorld* World = RestWorld.Get())
	{
		World->GetTimerManager().ClearTimer(MontageTimer);
	}
	if (MontageTask)
	{
		MontageTask->OnCompleted.RemoveAll(this);
		MontageTask->OnBlendOut.RemoveAll(this);
		MontageTask->OnInterrupted.RemoveAll(this);
		MontageTask->OnCancelled.RemoveAll(this);
		MontageTask->EndTask();
		MontageTask = nullptr;
	}
	if (bStopAnimation && PlayingMontage)
	{
		UAbilitySystemComponent* ASC = RestASC.Get();
		if (ASC && ASC->GetAvatarActor() == RestCharacter.Get() && ASC->GetAnimatingAbility() == this)
		{
			ASC->CurrentMontageStop(0.1f);
		}
		else if (ATerCharacter* Character = RestCharacter.Get())
		{
			if (UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance())
			{
				Anim->Montage_Stop(0.1f, PlayingMontage);
			}
		}
		PlayingMontage = nullptr;
	}
}

void UTerGameplayAbility_Rest::HandleMontageCompleted()
{
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	if (Phase == EPhase::Sitting)
	{
		Phase = EPhase::Covering;
		PlayMontage(RestAction->GetSeatedLoopMontage());
		TryProcessCoveredRest();
	}
	else if (Phase == EPhase::Rising)
	{
		bStandFinished = true;
		TryFinishRise();
	}
}

void UTerGameplayAbility_Rest::BeginCover()
{
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	bFogActive = true;
	const float Timeout = FMath::Max(0.01f, RestAction->GetCoverTimeout());
	GetWorld()->GetTimerManager().SetTimer(FogTimer, this, &ThisClass::HandleCoverTimeout, Timeout);
	BroadcastPresentation(ETerRestPresentationEvent::CoverStarted, Timeout);
}

void UTerGameplayAbility_Rest::NotifyFogCovered()
{
	if (!IsActive() || bEnding || bFogCovered || (Phase != EPhase::Covering && Phase != EPhase::Sitting))
	{
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(FogTimer);
	bFogCovered = true;
	BroadcastPresentation(ETerRestPresentationEvent::Covered);
	TryProcessCoveredRest();
}

void UTerGameplayAbility_Rest::TryProcessCoveredRest()
{
	if (!IsActive() || bEnding || Phase != EPhase::Covering || !bFogCovered) return;
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	Phase = EPhase::Processing;
	if (bProcessRest)
	{
		if (!ProcessRest())
		{
			Abort();
			return;
		}
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	if (bSeatedStart && !bExitInputEnabled)
	{
		// GameMode owns the cover and releases exit input after its fade-in.
		Phase = EPhase::Waiting;
		bFogActive = false;
		return;
	}
	Phase = EPhase::Holding;
	const float Hold = RestAction->GetCoveredHoldDuration();
	if (FMath::IsFinite(Hold) && Hold > 0.0f)
	{
		GetWorld()->GetTimerManager().SetTimer(FogTimer, this, &ThisClass::BeginReveal, Hold);
	}
	else
	{
		BeginReveal();
	}
}

bool UTerGameplayAbility_Rest::ProcessRest()
{
	if (bProcessedRest)
	{
		return IsSessionCurrent();
	}
	bProcessedRest = true;
	ATerPlayerState* Player = Cast<ATerPlayerState>(RestASC->GetOwnerActor());
	if (!Player || !Player->RestoreForRestOrRespawn())
	{
		UE_LOG(LogTer, Warning, TEXT("Rest '%s': incomplete player recovery; continuing reset/record/save."), *GetNameSafe(RestPoint.Get()));
	}
	if (!IsSessionCurrent())
	{
		return false;
	}
	UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
	if (!Reset || !Reset->RequestWorldReset(ETerWorldResetReason::Rest))
	{
		UE_LOG(LogTer, Warning, TEXT("Rest '%s': world reset request failed."), *GetNameSafe(RestPoint.Get()));
	}
	if (!IsSessionCurrent())
	{
		return false;
	}
	UTerWorldProgressComponent* Progress = RestPoint->FindComponentByClass<UTerWorldProgressComponent>();
	const bool bRestChanged = Progress && Progress->RecordAsLastRest();
	if (!bRestChanged)
	{
		const UTerWorldProgressSubsystem* WorldProgress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>();
		const bool bAlreadyRecorded = Progress && Progress->IsPersistentParticipant() && Progress->IsProgressReady()
			&& WorldProgress && WorldProgress->IsProgressReady() && GetWorld()->GetNetMode() != NM_Client
			&& Progress->GetPersistentId().IsValid()
			&& WorldProgress->GetLastRestPoint().MapPackage == WorldProgress->GetCurrentMapPackage()
			&& WorldProgress->GetLastRestId() == Progress->GetPersistentId();
		if (!bAlreadyRecorded)
		{
			UE_LOG(LogTer, Warning, TEXT("Rest '%s': last-rest recording failed."), *GetNameSafe(RestPoint.Get()));
		}
	}
	if (!IsSessionCurrent())
	{
		return false;
	}
	UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	UTerSaveGameSubsystem* Save = GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const UTerExperienceManagerComponent* Experience = GameState
		? GameState->FindComponentByClass<UTerExperienceManagerComponent>() : nullptr;
	if (!Experience || !Experience->IsExperienceLoaded() || !Experience->GetCurrentExperienceChecked()->bSupportsSaveRuntime)
	{
		UE_LOG(LogTer, Verbose, TEXT("Rest '%s': skipping AutoSave; Experience does not support save runtime."), *GetNameSafe(RestPoint.Get()));
	}
	else if (!Save || !Save->RequestAutoSave())
	{
		UE_LOG(LogTer, Warning, TEXT("Rest '%s': AutoSave request failed."), *GetNameSafe(RestPoint.Get()));
	}
	return IsSessionCurrent();
}

void UTerGameplayAbility_Rest::BeginReveal()
{
	if (!IsActive() || bEnding || Phase != EPhase::Holding)
	{
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	Phase = EPhase::Revealing;
	const float Timeout = FMath::Max(0.01f, RestAction->GetRevealTimeout());
	GetWorld()->GetTimerManager().SetTimer(FogTimer, this, &ThisClass::HandleRevealTimeout, Timeout);
	BroadcastPresentation(ETerRestPresentationEvent::RevealStarted, Timeout);
}

void UTerGameplayAbility_Rest::BeginRise()
{
	if (!IsActive() || bEnding || Phase != EPhase::Waiting) return;
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	Phase = EPhase::Rising;
	BroadcastPresentation(ETerRestPresentationEvent::RiseStarted);
	if (!IsSessionCurrent()) return;
	PlayMontage(RestAction->GetStandMontage());
}

void UTerGameplayAbility_Rest::NotifyFogRevealed()
{
	if (!IsActive() || bEnding || Phase != EPhase::Revealing || bFogRevealed)
	{
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(FogTimer);
	bFogRevealed = true;
	bFogActive = false;
	Phase = EPhase::Waiting;
	BroadcastPresentation(ETerRestPresentationEvent::Revealed);
}

void UTerGameplayAbility_Rest::TryFinishRise()
{
	if (IsActive() && !bEnding && Phase == EPhase::Rising && bStandFinished)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UTerGameplayAbility_Rest::BroadcastPresentation(ETerRestPresentationEvent Event, float Duration)
{
	UGameInstance* GameInstance = RestWorld.IsValid() ? RestWorld->GetGameInstance() : nullptr;
	UGameplayMessageSubsystem* Messages = GameInstance ? GameInstance->GetSubsystem<UGameplayMessageSubsystem>() : nullptr;
	if (!Messages)
	{
		return;
	}
	FTerRestPresentationMessage Message;
	Message.PlayerState = RestASC.IsValid() ? Cast<ATerPlayerState>(RestASC->GetOwnerActor()) : nullptr;
	Message.Character = RestCharacter.Get();
	Message.RestPoint = RestPoint.Get();
	Message.Session = this;
	Message.Event = Event;
	Message.FallbackDuration = Duration;
	Message.bExternalPresentation = bSeatedStart && !bExitInputEnabled;
	Messages->BroadcastMessage(TerPlayerTags::Message_Rest_Presentation, Message);
}

void UTerGameplayAbility_Rest::HandleCoverTimeout()
{
	UE_LOG(LogTer, Warning, TEXT("Rest '%s': no fog-covered signal; using authored cover timeout."), *GetNameSafe(RestPoint.Get()));
	NotifyFogCovered();
}

void UTerGameplayAbility_Rest::HandleRevealTimeout()
{
	UE_LOG(LogTer, Warning, TEXT("Rest '%s': no fog-revealed signal; using authored reveal timeout."), *GetNameSafe(RestPoint.Get()));
	NotifyFogRevealed();
}

void UTerGameplayAbility_Rest::HandleMontageInterrupted()
{
	Abort();
}

void UTerGameplayAbility_Rest::HandleDamaged(FGameplayEventData Payload)
{
	Abort();
}

void UTerGameplayAbility_Rest::HandleActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	Abort();
}

void UTerGameplayAbility_Rest::HandleInvalidState(FGameplayTag Tag, int32 Count)
{
	if (Count > 0)
	{
		Abort();
	}
}

void UTerGameplayAbility_Rest::Abort()
{
	if (IsActive() && !bEnding)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UTerGameplayAbility_Rest::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bEnding || !IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}
	if (ScopeLockCount > 0)
	{
		WaitingToExecute.Add(FPostLockDelegate::CreateUObject(this, &ThisClass::EndAbility,
			Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled));
		return;
	}
	bEnding = true;
	if (UWorld* World = RestWorld.Get())
	{
		World->GetTimerManager().ClearTimer(FogTimer);
	}
	if (UAbilitySystemComponent* ASC = RestASC.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).Remove(DeadHandle);
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).Remove(ReactingHandle);
	}
	StopRestMontage();
	if (AActor* Target = RestPoint.Get())
	{
		Target->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
	}
	if (ATerCharacter* Character = RestCharacter.Get())
	{
		Character->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
		if (bMovementLocked)
		{
			Character->bUseControllerRotationYaw = bPreviousControllerYaw;
			UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
			const UAbilitySystemComponent* ASC = RestASC.Get();
			if (Movement->MovementMode == MOVE_None && ASC && !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
			{
				Movement->SetMovementMode(static_cast<EMovementMode>(PreviousMovementMode), PreviousCustomMode);
			}
		}
	}
	if (bFogActive && bWasCancelled)
	{
		BroadcastPresentation(ETerRestPresentationEvent::Aborted);
	}
	bFogActive = false;
	if (bRestStartedSent)
	{
		bRestStartedSent = false;
		BroadcastPresentation(ETerRestPresentationEvent::RestEnded);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	RestAction = nullptr;
	RestCharacter.Reset();
	RestPoint.Reset();
	RestASC.Reset();
	RestWorld.Reset();
}
