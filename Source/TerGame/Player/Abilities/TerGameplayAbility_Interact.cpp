#include "Player/Abilities/TerGameplayAbility_Interact.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Interaction/Action/TerInteractionAction.h"
#include "Interaction/TerInteractable.h"
#include "MotionWarpingComponent.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Component/TerInteractionComponent.h"
#include "Player/Abilities/TerAbilityTask_InteractionApproach.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"

namespace TerGameplayAbility_InteractPrivate
{
	const FName ArrivalWarpTarget(TEXT("Ter.Interaction.Arrival"));
}

UTerGameplayAbility_Interact::UTerGameplayAbility_Interact()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	SetAssetTags(FGameplayTagContainer(TerPlayerTags::State_Action_Interact));
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_Interact);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_InCombat);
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
	bReceivedApplyEvent = false;

	if (ActiveOption.Action && ActiveOption.Action->GetExecutionMode() == ETerInteractionExecutionMode::Delegated)
	{
		// Session abilities own approach and presentation before the generic apply notify.
		ExecuteSnapshot();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, !bApplied);
		return;
	}
	UAbilityTask_WaitGameplayEvent* DamageTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, TerPlayerEventTags::Damaged);
	DamageTask->EventReceived.AddDynamic(this, &ThisClass::HandleDamaged);
	DamageTask->ReadyForActivation();
	if (!ITerInteractable::Execute_TryGetInteractionApproachPlan(ActiveOption.Target.Get(), Character, ActiveOption, ApproachPlan))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	UTerAbilityTask_InteractionApproach* Task = UTerAbilityTask_InteractionApproach::CreateWithPlan(this, ActiveOption, ApproachPlan);
	Task->Finished.AddDynamic(this, &ThisClass::HandleApproachFinished);
	Task->ReadyForActivation();
}

void UTerGameplayAbility_Interact::HandleApproachFinished(bool bSucceeded)
{
	if (!IsActive()) return;
	ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	const UTerInteractionComponent* Interaction = Character ? Character->GetInteractionComponent() : nullptr;
	if (!bSucceeded || !Interaction)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	if (!Interaction->IsCurrentOptionValid(ActiveOption))
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Interaction: Option for '%s' was invalid at approach completion."),
			*GetNameSafe(ActiveOption.Target.Get()));
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	if (!ApproachPlan.Montage)
	{
		ExecuteSnapshot();
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, !bApplied);
		return;
	}
	ConfigureMotionWarping();
	UAbilityTask_WaitGameplayEvent* EventTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, TerPlayerTags::Event_Interaction_Apply, nullptr, true, true);
	EventTask->EventReceived.AddDynamic(this, &ThisClass::HandleApplyEvent);
	EventTask->ReadyForActivation();
	UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, ApproachPlan.Montage, 1.0f, NAME_None, true);
	MontageTask->OnCompleted.AddDynamic(this, &ThisClass::HandleMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	MontageTask->ReadyForActivation();
}

void UTerGameplayAbility_Interact::ConfigureMotionWarping()
{
	if (ApproachPlan.Mode != ETerInteractionApproachMode::Points || !ApproachPlan.bHasArrival
		|| !ApproachPlan.Montage || ApproachPlan.ArrivalFloor.ContainsNaN())
	{
		return;
	}
	ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	UMotionWarpingComponent* Warping = Character->FindComponentByClass<UMotionWarpingComponent>();
	if (!Warping)
	{
		Warping = NewObject<UMotionWarpingComponent>(Character);
		Warping->RegisterComponent();
		bCreatedMotionWarping = true;
	}
	InteractionMotionWarping = Warping;
	Warping->AddOrUpdateWarpTargetFromTransform(TerGameplayAbility_InteractPrivate::ArrivalWarpTarget, ApproachPlan.ArrivalFloor);
}

void UTerGameplayAbility_Interact::ReleaseMotionWarping()
{
	if (UMotionWarpingComponent* Warping = InteractionMotionWarping.Get())
	{
		Warping->RemoveWarpTarget(TerGameplayAbility_InteractPrivate::ArrivalWarpTarget);
		if (bCreatedMotionWarping)
		{
			Warping->DestroyComponent();
		}
	}
	InteractionMotionWarping.Reset();
	bCreatedMotionWarping = false;
}

void UTerGameplayAbility_Interact::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	ReleaseMotionWarping();
	ApproachPlan.Montage = nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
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
	if (!Character || !Interaction)
	{
		return false;
	}
	if (!Interaction->IsCurrentOptionValid(ActiveOption))
	{
		const TCHAR* Phase = bReceivedApplyEvent ? TEXT("Apply") : TEXT("immediate execution");
		UE_LOG(LogTer, Warning, TEXT("Ter.Interaction: Option for '%s' was invalid at %s."),
			*GetNameSafe(Target), Phase);
		return false;
	}
	if (!IsValid(Target) || !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass()))
	{
		return false;
	}

	// Execution can clear ActiveOption or destroy Target. Capture before calling the action.
	const bool bNotifyInteraction = ActiveOption.Action && ActiveOption.Action->ShouldBroadcastCompleted();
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
	if (!IsActive())
	{
		return;
	}

	bReceivedApplyEvent = true;
	ExecuteSnapshot();
}

void UTerGameplayAbility_Interact::HandleMontageCompleted()
{
	if (!bReceivedApplyEvent)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Interaction: Montage '%s' completed without receiving the apply event '%s'."),
			*GetNameSafe(ApproachPlan.Montage), *TerPlayerTags::Event_Interaction_Apply.GetTag().ToString());
	}
	if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, !bApplied);
}

void UTerGameplayAbility_Interact::HandleMontageInterrupted()
{
	if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
