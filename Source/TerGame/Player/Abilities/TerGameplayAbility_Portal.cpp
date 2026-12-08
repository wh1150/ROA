#include "Player/Abilities/TerGameplayAbility_Portal.h"

#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Interaction/Action/TerInteractionAction_Portal.h"
#include "Interaction/TerInteractable.h"
#include "Player/Abilities/TerAbilityTask_InteractionApproach.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
#include "TimerManager.h"

namespace TerGameplayAbility_PortalPrivate
{
	constexpr float PresentationGracePeriod = 1.0f;
}

UTerGameplayAbility_Portal::UTerGameplayAbility_Portal()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	SetAssetTags(FGameplayTagContainer(TerPlayerTags::State_Action_Portal));
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_Portal);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_InCombat);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Portal);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Rest);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);
	const FGameplayTag Actions[] =
	{
		TerPlayerTags::State_Action_Attack, TerPlayerTags::State_Action_ChargeInput,
		TerPlayerTags::State_Action_Charge, TerPlayerTags::State_Action_Dash,
		TerPlayerTags::State_Action_Guard, TerPlayerTags::State_Action_UseItem
	};
	for (const FGameplayTag Tag : Actions)
	{
		ActivationBlockedTags.AddTag(Tag);
		BlockAbilitiesWithTag.AddTag(Tag);
	}
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Interact);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Rest);
}

bool UTerGameplayAbility_Portal::Start(ATerCharacter* Character, AActor* Target, UTerInteractionAction_Portal* Action)
{
	UTerPlayerAbilitySystemComponent* ASC = IsValid(Character) ? Character->GetTerAbilitySystemComponent() : nullptr;
	const ATerPlayerController* PC = IsValid(Character) ? Cast<ATerPlayerController>(Character->GetController()) : nullptr;
	if (!ASC || !PC || PC->IsPauseMenuOpen() || PC->IsTransitionInputBlocked() || PC->IsLeaveGamePending()
		|| !IsValid(Action) || !Action->CanExecute(Character, Target)
		|| !Character->GetCharacterMovement()->IsMovingOnGround()
		|| !IsValid(Target) || !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass())
		|| !ITerInteractable::Execute_CanInteract(Target, Character))
	{
		return false;
	}

	FGameplayEventData Request;
	Request.Instigator = Character;
	Request.Target = Target;
	Request.OptionalObject = Action;
	FGameplayAbilitySpec Spec(StaticClass(), 1, INDEX_NONE, Action);
	return ASC->GiveAbilityAndActivateOnce(Spec, &Request).IsValid();
}

void UTerGameplayAbility_Portal::AbortForCharacter(ATerCharacter* Character)
{
	UTerPlayerAbilitySystemComponent* ASC = IsValid(Character) ? Character->GetTerAbilitySystemComponent() : nullptr;
	if (ASC && ASC->GetAvatarActor() == Character)
	{
		const FGameplayTagContainer Tags(TerPlayerTags::State_Action_Portal);
		ASC->CancelAbilities(&Tags);
	}
}

bool UTerGameplayAbility_Portal::IsSessionCurrent() const
{
	const ATerCharacter* Character = PortalCharacter.Get();
	const UAbilitySystemComponent* ASC = PortalASC.Get();
	const UWorld* World = PortalWorld.Get();
	const bool bBeforeCoverAcknowledgement = Phase == EPhase::Approaching || Phase == EPhase::Covering;
	return IsActive() && !bEnding && IsValid(Character) && World && !World->bIsTearingDown
		&& PortalTarget.IsValid() && IsValid(PortalAction)
		&& ASC && ASC->GetAvatarActor() == Character && Character->GetController() == PortalController.Get()
		&& PortalController.IsValid() && Character->HasAuthority() && Character->IsLocallyControlled()
		&& !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
		&& !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Reacting)
		&& !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_GuardStun)
		&& (!bBeforeCoverAcknowledgement || (!ASC->HasMatchingGameplayTag(TerPlayerTags::State_InCombat)
			&& ITerInteractable::Execute_CanInteract(PortalTarget.Get(), Character)));
}

void UTerGameplayAbility_Portal::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	PortalCharacter = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	PortalASC = GetAbilitySystemComponentFromActorInfo();
	PortalWorld = PortalCharacter.IsValid() ? PortalCharacter->GetWorld() : nullptr;
	PortalController = PortalCharacter.IsValid() ? PortalCharacter->GetController() : nullptr;
	PortalTarget = TriggerEventData ? const_cast<AActor*>(TriggerEventData->Target.Get()) : nullptr;
	PortalAction = TriggerEventData
		? const_cast<UTerInteractionAction_Portal*>(Cast<UTerInteractionAction_Portal>(TriggerEventData->OptionalObject.Get())) : nullptr;
	if (!IsSessionCurrent() || !PortalCharacter->GetCharacterMovement()->IsMovingOnGround()
		|| !CommitAbility(Handle, ActorInfo, ActivationInfo) || !IsSessionCurrent())
	{
		Abort();
		return;
	}

	ATerCharacter* Character = PortalCharacter.Get();
	Character->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	PortalTarget->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	UAbilitySystemComponent* ASC = PortalASC.Get();
	DeadHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).AddUObject(this, &ThisClass::HandleInvalidState);
	ReactingHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).AddUObject(this, &ThisClass::HandleInvalidState);
	GuardStunHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_GuardStun).AddUObject(this, &ThisClass::HandleInvalidState);
	UAbilityTask_WaitGameplayEvent* DamageTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, TerPlayerEventTags::Damaged);
	DamageTask->EventReceived.AddDynamic(this, &ThisClass::HandleDamaged);
	DamageTask->ReadyForActivation();
	Character->GetTerAbilitySystemComponent()->ResetActionInput();
	if (UTerLockOnComponent* LockOn = Character->FindComponentByClass<UTerLockOnComponent>())
	{
		LockOn->EndLockOn();
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}

	PortalController->SetIgnoreMoveInput(true);
	PortalController->SetIgnoreLookInput(true);
	bInputLocked = true;
	FTerInteractionOption Option;
	Option.Target = PortalTarget.Get();
	Option.Action = PortalAction;
	UTerAbilityTask_InteractionApproach* Task = UTerAbilityTask_InteractionApproach::Create(this, Option);
	Task->Finished.AddDynamic(this, &ThisClass::HandleApproachFinished);
	Task->ReadyForActivation();
}

void UTerGameplayAbility_Portal::HandleApproachFinished(bool bSucceeded)
{
	if (!IsSessionCurrent() || !bSucceeded
		|| !ITerInteractable::Execute_CanInteract(PortalTarget.Get(), PortalCharacter.Get()))
	{
		Abort();
		return;
	}
	ATerCharacter* Character = PortalCharacter.Get();
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	PreviousMovementMode = Movement->MovementMode;
	PreviousCustomMode = Movement->CustomMovementMode;
	bPreviousControllerYaw = Character->bUseControllerRotationYaw;
	bMovementLocked = true;
	Character->bUseControllerRotationYaw = false;
	Character->ConsumeMovementInputVector();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}

	Phase = EPhase::Covering;
	bFogActive = true;
	PortalWorld->GetTimerManager().SetTimer(FogTimer, this, &ThisClass::HandleCoverTimeout,
		PortalAction->CoverTimeout + TerGameplayAbility_PortalPrivate::PresentationGracePeriod);
	BroadcastPresentation(ETerPortalPresentationEvent::CoverStarted);
}

void UTerGameplayAbility_Portal::HandleCoverTimeout()
{
	UE_LOG(LogTer, Warning, TEXT("Portal: fog cover acknowledgement timed out; cancelling without teleport."));
	Abort();
}

void UTerGameplayAbility_Portal::NotifyFogCovered()
{
	if (Phase != EPhase::Covering)
	{
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	// Claim the acknowledgement before any synchronous movement/presentation callbacks.
	Phase = EPhase::Holding;
	PortalWorld->GetTimerManager().ClearTimer(FogTimer);
	BroadcastPresentation(ETerPortalPresentationEvent::Covered);
	FTransform Destination;
	// Holding already claims the cover acknowledgement; admission still applies before teleporting.
	if (!IsSessionCurrent()
		|| PortalASC->HasMatchingGameplayTag(TerPlayerTags::State_InCombat)
		|| !ITerInteractable::Execute_CanInteract(PortalTarget.Get(), PortalCharacter.Get())
		|| !PortalAction->TryGetDestination(PortalCharacter.Get(), PortalTarget.Get(), Destination))
	{
		Abort();
		return;
	}

	ATerCharacter* Character = PortalCharacter.Get();
	if (!Character->TeleportTo(Destination.GetLocation(), Destination.Rotator(), false, false))
	{
		UE_LOG(LogTer, Warning, TEXT("Portal '%s': destination is blocked."), *GetNameSafe(PortalTarget.Get()));
		Abort();
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	Character->GetCharacterMovement()->StopMovementImmediately();
	PortalController->SetControlRotation(Destination.Rotator());
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	if (PortalAction->CoveredHoldDuration > 0.0f)
	{
		PortalWorld->GetTimerManager().SetTimer(FogTimer, this, &ThisClass::BeginReveal, PortalAction->CoveredHoldDuration);
	}
	else
	{
		BeginReveal();
	}
}

void UTerGameplayAbility_Portal::BeginReveal()
{
	if (!IsSessionCurrent() || Phase != EPhase::Holding)
	{
		Abort();
		return;
	}
	Phase = EPhase::Revealing;
	PortalWorld->GetTimerManager().SetTimer(FogTimer, this, &ThisClass::NotifyFogRevealed,
		PortalAction->RevealTimeout + TerGameplayAbility_PortalPrivate::PresentationGracePeriod);
	BroadcastPresentation(ETerPortalPresentationEvent::RevealStarted);
}

void UTerGameplayAbility_Portal::NotifyFogRevealed()
{
	if (Phase != EPhase::Revealing || !IsActive() || bEnding)
	{
		return;
	}
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UTerGameplayAbility_Portal::BroadcastPresentation(ETerPortalPresentationEvent Event)
{
	if (!UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	FTerPortalPresentationMessage Message;
	Message.PlayerState = PortalASC.IsValid() ? Cast<ATerPlayerState>(PortalASC->GetOwnerActor()) : nullptr;
	Message.Character = PortalCharacter.Get();
	Message.Session = this;
	Message.Event = Event;
	if (Event == ETerPortalPresentationEvent::CoverStarted)
	{
		Message.Duration = PortalAction->CoverTimeout;
	}
	else if (Event == ETerPortalPresentationEvent::RevealStarted)
	{
		Message.Duration = PortalAction->RevealTimeout;
	}
	IncrementListLock();
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Portal_Presentation, Message);
	DecrementListLock();
}

void UTerGameplayAbility_Portal::HandleInvalidState(FGameplayTag Tag, int32 Count)
{
	if (Count > 0)
	{
		Abort();
	}
}

void UTerGameplayAbility_Portal::HandleDamaged(FGameplayEventData Payload)
{
	Abort();
}

void UTerGameplayAbility_Portal::HandleActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	Abort();
}

void UTerGameplayAbility_Portal::Abort()
{
	if (IsActive() && !bEnding)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UTerGameplayAbility_Portal::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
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
	if (UWorld* World = PortalWorld.Get())
	{
		World->GetTimerManager().ClearTimer(FogTimer);
	}
	if (UAbilitySystemComponent* ASC = PortalASC.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).Remove(DeadHandle);
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).Remove(ReactingHandle);
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_GuardStun).Remove(GuardStunHandle);
	}
	if (AActor* Target = PortalTarget.Get())
	{
		Target->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
	}
	if (ATerCharacter* Character = PortalCharacter.Get())
	{
		Character->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
		if (bMovementLocked)
		{
			Character->bUseControllerRotationYaw = bPreviousControllerYaw;
			UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
			const UAbilitySystemComponent* ASC = PortalASC.Get();
			if (Movement->MovementMode == MOVE_None && ASC
				&& !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
			{
				Movement->SetMovementMode(static_cast<EMovementMode>(PreviousMovementMode), PreviousCustomMode);
			}
		}
	}
	if (bInputLocked && PortalController.IsValid())
	{
		PortalController->SetIgnoreMoveInput(false);
		PortalController->SetIgnoreLookInput(false);
	}
	if (bFogActive)
	{
		BroadcastPresentation(bWasCancelled ? ETerPortalPresentationEvent::Aborted : ETerPortalPresentationEvent::Revealed);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	PortalAction = nullptr;
	PortalCharacter.Reset();
	PortalTarget.Reset();
	PortalController.Reset();
	PortalASC.Reset();
	PortalWorld.Reset();
}
