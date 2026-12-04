#include "Interaction/Action/TerInteractionAction.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "Ter.Interaction"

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

#if WITH_EDITOR
EDataValidationResult UTerInteractionAction::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	if (Approach.Mode != ETerInteractionApproachMode::Instant
		&& Approach.Mode != ETerInteractionApproachMode::Radius
		&& Approach.Mode != ETerInteractionApproachMode::Points)
	{
		Context.AddError(LOCTEXT("InvalidApproachMode", "Select the interaction approach mode again."));
		Result = EDataValidationResult::Invalid;
	}

	if (Approach.Mode == ETerInteractionApproachMode::Points && Approach.Points.IsEmpty())
	{
		Context.AddError(LOCTEXT("EmptyApproachPoints", "Points mode requires at least one approach point."));
		Result = EDataValidationResult::Invalid;
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
