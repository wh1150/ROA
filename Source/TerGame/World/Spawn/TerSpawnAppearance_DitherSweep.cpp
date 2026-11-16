#include "World/Spawn/TerSpawnAppearance_DitherSweep.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/StrongObjectPtr.h"
#include "World/Event/TerTransitionDitherComponent.h"
#include "World/Spawn/TerSpawnAppearanceComponent.h"

namespace TerSpawnAppearance_DitherSweepPrivate
{
	const FName OriginName(TEXT("DitherOrigin"));
	const FName FrontStartName(TEXT("DitherFrontStart"));
	const FName FrontSpeedName(TEXT("DitherFrontSpeed"));
	const FName BandName(TEXT("DitherBand"));
	const FName AppearName(TEXT("DitherAppear"));
}

bool UTerSpawnAppearance_DitherSweep::StartAppearance(APawn* Enemy, FSimpleDelegate OnFinished) const
{
	if (!IsValid(Enemy) || !Material || !FMath::IsFinite(Speed) || Speed <= 0.0f
		|| !FMath::IsFinite(Band) || Band <= 0.0f
		|| !FMath::IsFinite(RevealDuration) || RevealDuration < 0.0f)
	{
		return false;
	}

	const FVector Origin = Enemy->GetActorTransform().TransformPosition(OriginOffset);
	UWorld* World = Enemy->GetWorld();
	if (!World)
	{
		return false;
	}
	if (UTerSpawnAppearanceComponent* Running = Enemy->FindComponentByClass<UTerSpawnAppearanceComponent>())
	{
		Running->DestroyComponent();
	}

	UTerTransitionDitherComponent* Component = UTerTransitionDitherComponent::Begin(
		Enemy, Material, Origin, World->GetTimeSeconds(), Speed, Band, true);
	if (!Component)
	{
		return false;
	}
	const TWeakObjectPtr<APawn> WeakEnemy(Enemy);
	const TStrongObjectPtr<UMaterialInterface> RevealMaterial(Material.Get());
	const float RevealSeconds = RevealDuration;
	const float RevealBand = FMath::Max(Band, 1.0f);
	Component->OnFinished.AddLambda([WeakEnemy, RevealMaterial, Origin, RevealSeconds, RevealBand, OnFinished](AActor*, bool)
	{
		using namespace TerSpawnAppearance_DitherSweepPrivate;

		APawn* Target = WeakEnemy.Get();
		if (!Target)
		{
			return;
		}
		if (RevealSeconds == 0.0f)
		{
			OnFinished.ExecuteIfBound();
			return;
		}

		UWorld* RevealWorld = Target->GetWorld();
		if (!RevealWorld)
		{
			return;
		}

		FVector Center;
		FVector Extent;
		Target->GetActorBounds(false, Center, Extent);
		const double Reach = FVector::Dist(Center, Origin) + Extent.Size() + RevealBand;
		UMaterialInstanceDynamic* Overlay = UMaterialInstanceDynamic::Create(RevealMaterial.Get(), Target);
		Overlay->SetVectorParameterValue(OriginName, FLinearColor(Origin));
		Overlay->SetScalarParameterValue(FrontStartName, RevealWorld->GetTimeSeconds());
		Overlay->SetScalarParameterValue(FrontSpeedName, static_cast<float>(Reach / RevealSeconds));
		Overlay->SetScalarParameterValue(BandName, RevealBand);
		Overlay->SetScalarParameterValue(AppearName, 0.0f);
		UTerSpawnAppearanceComponent::BeginOverlay(Target, Overlay, RevealSeconds, OnFinished);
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
