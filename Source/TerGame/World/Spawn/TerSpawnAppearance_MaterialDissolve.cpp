#include "World/Spawn/TerSpawnAppearance_MaterialDissolve.h"

#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "World/Spawn/TerSpawnAppearanceComponent.h"

bool UTerSpawnAppearance_MaterialDissolve::StartAppearance(APawn* Enemy, FSimpleDelegate OnFinished) const
{
	return UTerSpawnAppearanceComponent::BeginDissolve(
		Enemy, Material, Duration, RevealDuration, MoveTemp(OnFinished)) != nullptr;
}

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult UTerSpawnAppearance_MaterialDissolve::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);
	if (!Material || !FMath::IsFinite(Duration) || Duration <= 0.0f)
	{
		Context.AddError(NSLOCTEXT("TerSpawnAppearance", "InvalidDissolve", "A material and positive Duration are required."));
		return EDataValidationResult::Invalid;
	}
	if (MaxDuration < Duration + RevealDuration)
	{
		Context.AddWarning(NSLOCTEXT("TerSpawnAppearance", "ShortDissolveTimeout", "MaxDuration is shorter than Duration + RevealDuration; combat readiness may precede the visual finish."));
	}
	return CombineDataValidationResults(Result, EDataValidationResult::Valid);
}
#endif
