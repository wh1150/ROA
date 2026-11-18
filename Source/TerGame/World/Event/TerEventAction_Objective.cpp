#include "World/Event/TerEventAction_Objective.h"

#include "GameFramework/Pawn.h"
#include "Player/TerPlayerState.h"
#include "World/Objective/TerObjectiveTrackerComponent.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "World/Objective/TerObjectiveSettings.h"
#endif

namespace TerEventAction_ObjectivePrivate
{
	UTerObjectiveTrackerComponent* FindTracker(const FTerEventExecutionContext& Context)
	{
		if (!IsValid(Context.PlayerPawn) || Context.PlayerPawn->GetWorld() != Context.World)
		{
			return nullptr;
		}
		ATerPlayerState* Player = Context.PlayerPawn->GetPlayerState<ATerPlayerState>();
		return Player ? Player->FindComponentByClass<UTerObjectiveTrackerComponent>() : nullptr;
	}

#if WITH_EDITOR
	void ValidateObjectiveId(FName Id, FDataValidationContext& Context)
	{
		const UDataTable* Table = GetDefault<UTerObjectiveSettings>()->ObjectiveTable.LoadSynchronous();
		if (Table && !Table->FindRow<FTerObjectiveRow>(Id, TEXT("Objective Action validation"), false))
		{
			Context.AddWarning(FText::FromString(FString::Printf(TEXT("ObjectiveId '%s' is absent from the objective table."), *Id.ToString())));
		}
	}
#endif
}

bool UTerEventAction_IssueObjective::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	UTerObjectiveTrackerComponent* Tracker = TerEventAction_ObjectivePrivate::FindTracker(Context);
	return Tracker && !ObjectiveId.IsNone() && Tracker->Issue(ObjectiveId, bResetProgress);
}

bool UTerEventAction_CompleteObjective::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	UTerObjectiveTrackerComponent* Tracker = TerEventAction_ObjectivePrivate::FindTracker(Context);
	return Tracker && !ObjectiveId.IsNone() && Tracker->Complete(ObjectiveId);
}

#if WITH_EDITOR
EDataValidationResult UTerEventAction_IssueObjective::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);
	TerEventAction_ObjectivePrivate::ValidateObjectiveId(ObjectiveId, Context);
	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}

EDataValidationResult UTerEventAction_CompleteObjective::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);
	TerEventAction_ObjectivePrivate::ValidateObjectiveId(ObjectiveId, Context);
	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}
#endif
