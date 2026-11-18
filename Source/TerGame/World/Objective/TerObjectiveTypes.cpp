#include "World/Objective/TerObjectiveTypes.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult FTerObjectiveRow::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = FTableRowBase::IsDataValid(Context);
	if (EventTag.IsValid() && RequiredCount < 1)
	{
		Context.AddWarning(FText::FromString(TEXT("An objective with an EventTag requires RequiredCount >= 1.")));
	}
	return Result;
}
#endif
