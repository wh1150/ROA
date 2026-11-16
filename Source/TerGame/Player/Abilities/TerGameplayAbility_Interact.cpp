#include "Player/Abilities/TerGameplayAbility_Interact.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Interaction/TerInteractable.h"
#include "Interaction/Action/TerInteractionAction_Rest.h"
#include "Interaction/Action/TerInteractionAction_Portal.h"
#include "Interaction/Action/TerInteractionAction_Pickup.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/Component/TerInteractionComponent.h"
#include "Player/Abilities/TerAbilityTask_InteractionApproach.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"

UTerGameplayAbility_Interact::UTerGameplayAbility_Interact()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	SetAssetTags(FGameplayTagContainer(TerPlayerTags::State_Action_Interact));
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_Interact);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Attack);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_ChargeInput);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Charge);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Guard);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_UseItem);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Rest);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Portal);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Interact);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Attack);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_ChargeInput);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Charge);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Dash);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Guard);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_UseItem);
}

void UTerGameplayAbility_Interact::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	ATerCharacter* Character = Cast<ATerCharacter>(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr);
	const UTerInteractionComponent* Interaction = Character ? Character->GetInteractionComponent() : nullptr;
	const FTerInteractionOption* SelectedOption = Interaction ? Interaction->GetSelectedOption() : nullptr;
	if (!Character || !SelectedOption || !Interaction->IsCurrentOptionValid(*SelectedOption)
		|| !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ActiveOption = *SelectedOption;
	bApplied = false;
	if (ActiveOption.Action && (ActiveOption.Action->IsA<UTerInteractionAction_Rest>()
		|| ActiveOption.Action->IsA<UTerInteractionAction_Portal>()))
	{
		// Session abilities own approach and presentation before the generic apply notify.
		ExecuteSnapshot();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, !bApplied);
		return;
	}
	UAbilityTask_WaitGameplayEvent* DamageTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, TerPlayerEventTags::Damaged);
	DamageTask->EventReceived.AddDynamic(this, &ThisClass::HandleDamaged);
	DamageTask->ReadyForActivation();
	UTerAbilityTask_InteractionApproach* Task = UTerAbilityTask_InteractionApproach::Create(this, ActiveOption);
	Task->Finished.AddDynamic(this, &ThisClass::HandleApproachFinished);
	Task->ReadyForActivation();
}

void UTerGameplayAbility_Interact::HandleApproachFinished(bool bSucceeded)
{
	if (!IsActive()) return;
	ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	const UTerInteractionComponent* Interaction = Character ? Character->GetInteractionComponent() : nullptr;
	if (!bSucceeded || !Interaction || !Interaction->IsCurrentOptionValid(ActiveOption))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	if (AActor* Target = ActiveOption.Target.Get(); Target && !ITerInteractable::Execute_RequiresInteractionApproach(Target, Character, ActiveOption))
	{
		FVector Direction = Target->GetActorLocation() - Character->GetActorLocation();
		Direction.Z = 0.0f;
		if (!Direction.IsNearlyZero()) Character->SetActorRotation(Direction.Rotation());
	}
	if (!ActiveOption.Montage)
	{
		ExecuteSnapshot();
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, !bApplied);
		return;
	}
	UAbilityTask_WaitGameplayEvent* EventTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, TerPlayerTags::Event_Interaction_Apply, nullptr, true, true);
	EventTask->EventReceived.AddDynamic(this, &ThisClass::HandleApplyEvent);
	EventTask->ReadyForActivation();
	UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None, ActiveOption.Montage, 1.0f, NAME_None, true);
	MontageTask->OnCompleted.AddDynamic(this, &ThisClass::HandleMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	MontageTask->ReadyForActivation();
}

void UTerGameplayAbility_Interact::HandleDamaged(FGameplayEventData Payload)
{
	if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

bool UTerGameplayAbility_Interact::ExecuteSnapshot()
{
	if (bApplied)
	{
		return false;
	}
	ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	AActor* Target = ActiveOption.Target.Get();
	const UTerInteractionComponent* Interaction = Character ? Character->GetInteractionComponent() : nullptr;
	if (!Character || !Interaction || !Interaction->IsCurrentOptionValid(ActiveOption)
		|| !IsValid(Target) || !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass()))
	{
		return false;
	}

	// Execution can clear ActiveOption or destroy Target. Capture before calling the action.
	const bool bNotifyInteraction = ActiveOption.Action
		&& !ActiveOption.Action->IsA<UTerInteractionAction_Rest>()
		&& !ActiveOption.Action->IsA<UTerInteractionAction_Portal>()
		&& !ActiveOption.Action->IsA<UTerInteractionAction_Pickup>();
	FGameplayEventData Event;
	Event.Target = Target;
	Event.Instigator = Character;
	bApplied = ITerInteractable::Execute_ExecuteInteractionOption(Target, Character, ActiveOption);
	if (bApplied && bNotifyInteraction)
	{
		UTerPlayerEventLibrary::SendPlayerGameplayEvent(Character, TerPlayerEventTags::Interact_Completed, Event);
	}
	return bApplied;
}

void UTerGameplayAbility_Interact::HandleApplyEvent(FGameplayEventData Payload)
{
	if (!IsActive()) return;
	ExecuteSnapshot();
}

void UTerGameplayAbility_Interact::HandleMontageCompleted()
{
	if (!bApplied)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Interaction: Montage '%s' completed without receiving the apply event '%s'."),
			*GetNameSafe(ActiveOption.Montage), *TerPlayerTags::Event_Interaction_Apply.GetTag().ToString());
	}
	if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, !bApplied);
}

void UTerGameplayAbility_Interact::HandleMontageInterrupted()
{
	if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
