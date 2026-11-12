#include "World/Event/TerTransitionDitherComponent.h"

#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "World/Event/TerTransitionActorFilter.h"

namespace TerTransitionDitherComponentPrivate
{
	const FName OriginName(TEXT("DitherOrigin"));
	const FName FrontStartName(TEXT("DitherFrontStart"));
	const FName FrontSpeedName(TEXT("DitherFrontSpeed"));
	const FName BandName(TEXT("DitherBand"));
	const FName AppearName(TEXT("DitherAppear"));

	/** Lower bound so even tiny or bound-less actors show the dither for a moment. */
	constexpr double MinSeconds = 0.25;
}

UTerTransitionDitherComponent::UTerTransitionDitherComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bAutoActivate = true;
}

UTerTransitionDitherComponent* UTerTransitionDitherComponent::Begin(AActor* Target, UMaterialInterface* Material, const FVector& Origin,
	double FrontStartTime, float Speed, float Band, bool bAppear)
{
	if (TerTransitionActorFilter::IsExcluded(Target) || !Material || !Target->GetWorld())
	{
		return nullptr;
	}
	if (UTerTransitionDitherComponent* Running = Target->FindComponentByClass<UTerTransitionDitherComponent>())
	{
		Running->Cancel();
	}
	UTerTransitionDitherComponent* Component = NewObject<UTerTransitionDitherComponent>(Target);
	Component->RegisterComponent();
	Component->Apply(Material, Origin, FrontStartTime, Speed, Band, bAppear);
	return Component;
}

void UTerTransitionDitherComponent::Apply(UMaterialInterface* Material, const FVector& Origin, double FrontStartTime, float Speed, float Band,
	bool bInAppear)
{
	using namespace TerTransitionDitherComponentPrivate;

	AActor* Owner = GetOwner();
	bAppear = bInAppear;
	DitherMID = UMaterialInstanceDynamic::Create(Material, this);
	const float SafeSpeed = FMath::Max(Speed, 1.0f);
	const float SafeBand = FMath::Max(Band, 1.0f);
	DitherMID->SetVectorParameterValue(OriginName, FLinearColor(Origin));
	DitherMID->SetScalarParameterValue(FrontStartName, static_cast<float>(FrontStartTime));
	DitherMID->SetScalarParameterValue(FrontSpeedName, SafeSpeed);
	DitherMID->SetScalarParameterValue(BandName, SafeBand);
	DitherMID->SetScalarParameterValue(AppearName, bAppear ? 1.0f : 0.0f);

	TArray<AActor*> Actors;
	Owner->GetAttachedActors(Actors, true, true);
	Actors.Add(Owner);
	for (AActor* Actor : Actors)
	{
		if (TerTransitionActorFilter::IsExcluded(Actor))
		{
			continue;
		}
		TArray<UMeshComponent*> Meshes;
		Actor->GetComponents<UMeshComponent>(Meshes);
		for (UMeshComponent* Mesh : Meshes)
		{
			if (!bAppear && Mesh->GetMobility() != EComponentMobility::Movable
				&& !OriginalCastShadows.Contains(Mesh))
			{
				OriginalCastShadows.Add(Mesh, Mesh->CastShadow);
				Mesh->SetCastShadow(false);
			}

			for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
			{
				FTerTransitionDitherSlot& Slot = Slots.AddDefaulted_GetRef();
				Slot.Component = Mesh;
				Slot.Index = Index;
				Slot.Material = Mesh->GetMaterial(Index);
				Mesh->SetMaterial(Index, DitherMID);
			}
		}
	}
	bRestored = false;

	// The front has fully crossed the actor once it passes the far side of its bounds plus the band.
	FVector Center;
	FVector Extent;
	Owner->GetActorBounds(false, Center, Extent);
	const double Far = FVector::Dist(Center, Origin) + Extent.Size() + SafeBand;
	const double Now = GetWorld()->GetTimeSeconds();
	EndTime = FMath::Max(FrontStartTime + Far / SafeSpeed, Now + MinSeconds);
}

void UTerTransitionDitherComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bRestored && GetWorld()->GetTimeSeconds() >= EndTime)
	{
		FinishNow();
	}
}

void UTerTransitionDitherComponent::FinishNow()
{
	if (bRestored)
	{
		return;
	}
	Restore();
	AActor* Owner = GetOwner();
	const bool bWasAppear = bAppear;
	FTerTransitionDitherFinished Finished = MoveTemp(OnFinished);
	DestroyComponent();
	Finished.Broadcast(Owner, bWasAppear);
}

void UTerTransitionDitherComponent::Cancel()
{
	OnFinished.Clear();
	Restore();
	DestroyComponent();
}

void UTerTransitionDitherComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	Restore();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UTerTransitionDitherComponent::Restore()
{
	if (bRestored)
	{
		return;
	}
	bRestored = true;
	for (const FTerTransitionDitherSlot& Slot : Slots)
	{
		UMeshComponent* Mesh = Slot.Component.Get();
		// Leave slots someone else changed during the dither untouched.
		if (Mesh && Mesh->GetMaterial(Slot.Index) == DitherMID)
		{
			Mesh->SetMaterial(Slot.Index, Slot.Material);
		}
	}
	Slots.Reset();

	for (const TPair<TWeakObjectPtr<UMeshComponent>, bool>& Entry : OriginalCastShadows)
	{
		if (UMeshComponent* Mesh = Entry.Key.Get())
		{
			Mesh->SetCastShadow(Entry.Value);
		}
	}
	OriginalCastShadows.Reset();
}
