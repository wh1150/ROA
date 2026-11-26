#include "Interaction/Action/TerInteractionAction.h"

void UTerInteractionAction::OnTargetBeginPlay(AActor* Target)
{
}

void UTerInteractionAction::OnTargetEndPlay()
{
}

UWorld* UTerInteractionAction::GetWorld() const
{
	return HasAnyFlags(RF_ClassDefaultObject) || !GetOuter() ? nullptr : GetOuter()->GetWorld();
}

ETerInteractionExecutionMode UTerInteractionAction::GetExecutionMode() const
{
	return ETerInteractionExecutionMode::Generic;
}

bool UTerInteractionAction::ShouldBroadcastCompleted() const
{
	return true;
}

bool UTerInteractionAction::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	return Interactor != nullptr && Target != nullptr;
}

bool UTerInteractionAction::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	return false;
}
