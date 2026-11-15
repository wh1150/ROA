#include "World/Event/TerEventAction_Objective.h"

#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TerLogChannels.h"
#include "World/Objective/TerObjectiveTrackerComponent.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "World/Objective/TerObjectiveSettings.h"
#endif

namespace TerEventAction_ObjectivePrivate
{
	UTerObjectiveTrackerComponent* FindTracker(const FTerEventExecutionContext& Context)
	{
		if (!IsValid(Context.PlayerPawn) || !Context.PlayerPawn->HasAuthority()
			|| Context.PlayerPawn->GetWorld() != Context.World)
		{
			return nullptr;
		}
		return UTerObjectiveTrackerComponent::Find(Cast<APlayerController>(Context.PlayerPawn->GetController()));
	}

#if WITH_EDITOR
	void ValidateId(FName Id, FName SubKey, FDataValidationContext& Context)
	{
		const UDataTable* Table = GetDefault<UTerObjectiveSettings>()->ObjectiveTable.LoadSynchronous();
		if (!Table)
		{
			Context.AddWarning(FText::FromString(TEXT("Configure a loadable Objective DT to validate ObjectiveId.")));
			return;
		}
		const FTerObjectiveRow* Row = Table->GetRowStruct() == FTerObjectiveRow::StaticStruct()
			? Table->FindRow<FTerObjectiveRow>(Id, TEXT("Trigger Objective validation"), false) : nullptr;
		if (!Row)
		{
			Context.AddWarning(FText::FromString(FString::Printf(TEXT("Unknown ObjectiveId '%s'."), *Id.ToString())));
		}
		else if (!SubKey.IsNone() && !Row->SubObjectives.ContainsByPredicate([SubKey](const FTerObjectiveSubDefinition& Sub)
		{
			return Sub.Key == SubKey;
		}))
		{
			Context.AddWarning(FText::FromString(FString::Printf(TEXT("Unknown sub-objective '%s/%s'."), *Id.ToString(), *SubKey.ToString())));
		}
	}
#endif
}

bool UTerEventAction_IssueObjective::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	UTerObjectiveTrackerComponent* Tracker = TerEventAction_ObjectivePrivate::FindTracker(Context);
	if (Tracker && Tracker->IsTableLoading())
	{
		UE_LOG(LogTer, Warning, TEXT("Issue Main Objective '%s' failed: objective table still loading."), *ObjectiveId.ToString());
		return false;
	}

	FString Error;
	if (!Tracker || !Tracker->Issue(ObjectiveId, ETerObjectiveLayer::Main, {}, Error))
	{
		UE_LOG(LogTer, Warning, TEXT("Issue Main Objective '%s' failed: %s"), *ObjectiveId.ToString(), *Error);
		return false;
	}
	return true;
}

bool UTerEventAction_SatisfySubObjective::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	UTerObjectiveTrackerComponent* Tracker = TerEventAction_ObjectivePrivate::FindTracker(Context);
	if (Tracker && Tracker->IsTableLoading())
	{
		UE_LOG(LogTer, Warning, TEXT("Satisfy Main Sub-Objective '%s/%s' failed: objective table still loading."),
			*ObjectiveId.ToString(), *SubObjectiveKey.ToString());
		return false;
	}

	FString Error;
	if (!Tracker || !Tracker->SatisfySubObjective(ObjectiveId, ETerObjectiveLayer::Main, {}, SubObjectiveKey, Error))
	{
		UE_LOG(LogTer, Warning, TEXT("Satisfy Main Sub-Objective '%s/%s' failed: %s"),
			*ObjectiveId.ToString(), *SubObjectiveKey.ToString(), *Error);
		return false;
	}
	return true;
}

#if WITH_EDITOR
EDataValidationResult UTerEventAction_IssueObjective::IsDataValid(FDataValidationContext& Context) const
{
	TerEventAction_ObjectivePrivate::ValidateId(ObjectiveId, NAME_None, Context);
	return Super::IsDataValid(Context);
}

EDataValidationResult UTerEventAction_SatisfySubObjective::IsDataValid(FDataValidationContext& Context) const
{
	TerEventAction_ObjectivePrivate::ValidateId(ObjectiveId, SubObjectiveKey, Context);
	if (SubObjectiveKey.IsNone())
	{
		Context.AddWarning(FText::FromString(TEXT("Satisfy Sub-Objective requires a key.")));
	}
	return Super::IsDataValid(Context);
}
#endif
