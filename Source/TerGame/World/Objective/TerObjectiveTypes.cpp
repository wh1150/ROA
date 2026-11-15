#include "World/Objective/TerObjectiveTypes.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

bool FTerObjectiveRow::Validate(FString& OutError) const
{
	if (SubObjectives.IsEmpty())
	{
		OutError = TEXT("An objective needs at least one sub-objective.");
		return false;
	}

	TSet<FName> Keys;
	for (const FTerObjectiveSubDefinition& Sub : SubObjectives)
	{
		const ETerObjectiveSignalSource Source = Sub.Condition.Source;
		const bool bTargetCondition = Sub.bHasCondition
			&& (Source == ETerObjectiveSignalSource::TargetReached || Source == ETerObjectiveSignalSource::InteractionCompleted
				|| Source == ETerObjectiveSignalSource::TargetKilled || Source == ETerObjectiveSignalSource::SpawnedEnemyDefeated);
		if (Sub.Key.IsNone() || Keys.Contains(Sub.Key) || Sub.TargetCount < 0
			|| (Sub.bHasCondition && !Sub.Condition.IsValid()) || ((Sub.bShowMarker || bTargetCondition) && Sub.TargetId.IsNone()))
		{
			OutError = FString::Printf(TEXT("Invalid or duplicate sub-objective '%s': check key, count, condition and target ID."), *Sub.Key.ToString());
			return false;
		}
		Keys.Add(Sub.Key);
	}
	return true;
}

#if WITH_EDITOR
EDataValidationResult FTerObjectiveRow::IsDataValid(FDataValidationContext& Context) const
{
	FString Error;
	if (!Validate(Error))
	{
		Context.AddError(FText::FromString(Error));
		return EDataValidationResult::Invalid;
	}
	return EDataValidationResult::Valid;
}
#endif
