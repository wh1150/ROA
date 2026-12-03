#include "Interaction/Action/TerInteractionAction_SetActive.h"

#include "Character/TerCharacter.h"
#include "GameFramework/Actor.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventActivatable.h"

namespace TerInteractionAction_SetActivePrivate
{
	bool IsValidEventTarget(const AActor* EventTarget, const UWorld* World)
	{
		return IsValid(EventTarget)
			&& !EventTarget->IsActorBeingDestroyed()
			&& EventTarget->GetWorld() == World
			&& EventTarget->HasAuthority()
			&& EventTarget->GetClass()->ImplementsInterface(UTerEventActivatable::StaticClass());
	}
}

UTerInteractionAction_SetActive::UTerInteractionAction_SetActive()
{
	Verb = NSLOCTEXT("TerInteractionAction_SetActive", "InteractVerb", "작동");
}

bool UTerInteractionAction_SetActive::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	if (!IsValid(Interactor) || !Interactor->HasAuthority()
		|| !IsValid(Target) || Target->IsActorBeingDestroyed() || !Target->HasAuthority())
	{
		return false;
	}

	const UWorld* World = Target->GetWorld();
	if (!World || World != Interactor->GetWorld())
	{
		return false;
	}

	for (const AActor* EventTarget : Targets)
	{
		if (TerInteractionAction_SetActivePrivate::IsValidEventTarget(EventTarget, World))
		{
			return true;
		}
	}

	return false;
}

bool UTerInteractionAction_SetActive::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	if (!CanExecute_Implementation(Interactor, Target))
	{
		return false;
	}

	const UWorld* World = Target->GetWorld();
	bool bApplied = false;
	for (AActor* EventTarget : Targets)
	{
		if (!TerInteractionAction_SetActivePrivate::IsValidEventTarget(EventTarget, World))
		{
			UE_LOG(LogTer, Warning, TEXT("Interaction action %s: cannot set event active on target %s; skipping."),
				*GetPathName(), *GetPathNameSafe(EventTarget));
			continue;
		}

		ITerEventActivatable::Execute_SetEventActive(EventTarget, bActive, false);
		bApplied = true;
	}

	return bApplied;
}
