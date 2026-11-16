#include "World/Spawn/TerSpawnAppearance_DitherSweep.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "World/Event/TerTransitionDitherComponent.h"

bool UTerSpawnAppearance_DitherSweep::StartAppearance(APawn* Enemy, FSimpleDelegate OnFinished) const
{
	if (!IsValid(Enemy) || !Material || !FMath::IsFinite(Speed) || Speed <= 0.0f
		|| !FMath::IsFinite(Band) || Band <= 0.0f)
	{
		return false;
	}

	const FVector Origin = Enemy->GetActorTransform().TransformPosition(OriginOffset);
	UWorld* World = Enemy->GetWorld();
	if (!World)
	{
		return false;
	}
	UTerTransitionDitherComponent* Component = UTerTransitionDitherComponent::Begin(
		Enemy, Material, Origin, World->GetTimeSeconds(), Speed, Band, true);
	if (!Component)
	{
		return false;
	}
	Component->OnFinished.AddLambda([OnFinished](AActor*, bool)
	{
		OnFinished.ExecuteIfBound();
	});
	return true;
}

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult UTerSpawnAppearance_DitherSweep::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);
	if (!Material || !FMath::IsFinite(Speed) || Speed <= 0.0f || !FMath::IsFinite(Band) || Band <= 0.0f)
	{
		Context.AddError(NSLOCTEXT("TerSpawnAppearance", "InvalidDither", "A material and positive Speed/Band are required."));
		return EDataValidationResult::Invalid;
	}
	return CombineDataValidationResults(Result, EDataValidationResult::Valid);
}
#endif
