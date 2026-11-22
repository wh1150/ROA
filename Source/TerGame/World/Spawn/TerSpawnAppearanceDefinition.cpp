#include "World/Spawn/TerSpawnAppearanceDefinition.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

bool UTerSpawnAppearanceDefinition::StartAppearanceWithTimeout(APawn* Enemy,
	FSimpleDelegate OnFinished, FSimpleDelegate StartTimeout) const
{
	StartTimeout.ExecuteIfBound();
	return StartAppearance(Enemy, MoveTemp(OnFinished));
}

void UTerSpawnAppearanceDefinition::SkipAppearance(APawn* Enemy) const
{
}

void UTerSpawnAppearanceDefinition::OnAppearanceTimedOut(APawn* Enemy) const
{
}

#if WITH_EDITOR
EDataValidationResult UTerSpawnAppearanceDefinition::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);
	if (!FMath::IsFinite(MaxDuration) || MaxDuration <= 0.0f)
	{
		Context.AddError(NSLOCTEXT("TerSpawnAppearance", "InvalidMaxDuration", "MaxDuration must be greater than zero."));
		return EDataValidationResult::Invalid;
	}
	if (!FMath::IsFinite(RevealDuration) || RevealDuration < 0.0f)
	{
		Context.AddError(NSLOCTEXT("TerSpawnAppearance", "InvalidRevealDuration", "RevealDuration must be finite and at least zero."));
		return EDataValidationResult::Invalid;
	}
	return CombineDataValidationResults(Result, EDataValidationResult::Valid);
}
#endif
