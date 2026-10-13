#include "Interaction/Action/TerInteractionAction.h"

UWorld* UTerInteractionAction::GetWorld() const
{
	return HasAnyFlags(RF_ClassDefaultObject) || !GetOuter() ? nullptr : GetOuter()->GetWorld();
}

bool UTerInteractionAction::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	return Interactor != nullptr && Target != nullptr;
}

void UTerInteractionAction::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
}
