#include "Interaction/Action/TerInteractionAction_StartEvent.h"

#include "Character/TerCharacter.h"
#include "GameFramework/PlayerController.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventHostComponent.h"

UTerInteractionAction_StartEvent::UTerInteractionAction_StartEvent()
{
	Verb = NSLOCTEXT("TerInteractionAction_StartEvent", "StartVerb", "시작");
}

UTerEventHostComponent* UTerInteractionAction_StartEvent::ResolveHost(const AActor* Target) const
{
	const AActor* HostActor = EventHost.Get();
	if (!HostActor)
	{
		HostActor = Target;
	}
	return UTerEventHostComponent::FindHostComponent(HostActor);
}

bool UTerInteractionAction_StartEvent::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	if (!IsValid(Interactor) || !IsValid(Target) || Interactor->GetWorld() != Target->GetWorld())
	{
		return false;
	}

	// Prompt queries call this often, so a missing host is reported only on Execute.
	const UTerEventHostComponent* Host = ResolveHost(Target);
	if (!Host || Host->GetWorld() != Target->GetWorld())
	{
		return false;
	}

	const APlayerController* Player = Cast<APlayerController>(Interactor->GetController());
	return Player && Player->IsLocalController() && Host->CanStartEvent();
}

bool UTerInteractionAction_StartEvent::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	UTerEventHostComponent* Host = ResolveHost(Target);
	if (!Host)
	{
		UE_LOG(LogTer, Warning, TEXT("Start Event Host %s: interaction target '%s' has no event host component."),
			*GetPathName(), *GetNameSafe(Target));
		return false;
	}

	return CanExecute(Interactor, Target) && Host->StartEvent(Interactor);
}
