#include "World/Spawn/TerSpawnAppearanceDefinition.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult UTerSpawnAppearanceDefinition::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);
	if (!FMath::IsFinite(MaxDuration) || MaxDuration <= 0.0f)
	{
		Context.AddError(NSLOCTEXT("TerSpawnAppearance", "InvalidMaxDuration", "MaxDuration must be greater than zero."));
		return EDataValidationResult::Invalid;
	}
	return CombineDataValidationResults(Result, EDataValidationResult::Valid);
}
#endif
