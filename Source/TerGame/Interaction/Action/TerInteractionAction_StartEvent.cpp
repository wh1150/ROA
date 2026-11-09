#include "Interaction/Action/TerInteractionAction_StartEvent.h"

#include "Character/TerCharacter.h"
#include "GameFramework/PlayerController.h"
#include "World/Event/TerEventHost.h"

UTerInteractionAction_StartEvent::UTerInteractionAction_StartEvent()
{
	Verb = NSLOCTEXT("TerInteractionAction_StartEvent", "StartVerb", "시작");
}

bool UTerInteractionAction_StartEvent::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	if (!IsValid(Interactor) || !IsValid(Target) || !IsValid(EventHost)
		|| EventHost->GetWorld() != Target->GetWorld() || Interactor->GetWorld() != Target->GetWorld())
	{
		return false;
	}

	const APlayerController* Player = Cast<APlayerController>(Interactor->GetController());
	return Player && Player->IsLocalController() && EventHost->CanStartEvent();
}

void UTerInteractionAction_StartEvent::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	if (CanExecute(Interactor, Target))
	{
		EventHost->StartEvent(Interactor);
	}
}
