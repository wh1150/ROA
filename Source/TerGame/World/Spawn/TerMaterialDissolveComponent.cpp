#include "World/Spawn/TerMaterialDissolveComponent.h"

#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "World/Event/TerTransitionActorFilter.h"

namespace TerMaterialDissolveComponentPrivate
{
	const FName AmountName(TEXT("DissolveAmount"));
}

UTerMaterialDissolveComponent::UTerMaterialDissolveComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

UTerMaterialDissolveComponent* UTerMaterialDissolveComponent::Begin(
	AActor* Target, UMaterialInterface* Material, float Duration, FSimpleDelegate OnFinished)
{
	if (TerTransitionActorFilter::IsExcluded(Target) || !Material || !Target->GetWorld()
		|| !FMath::IsFinite(Duration) || Duration <= 0.0f)
	{
		return nullptr;
	}
	if (UTerMaterialDissolveComponent* Running = Target->FindComponentByClass<UTerMaterialDissolveComponent>())
	{
		Running->DestroyComponent();
	}

	UTerMaterialDissolveComponent* Component = NewObject<UTerMaterialDissolveComponent>(Target);
	Component->RegisterComponent();
	Component->DissolveMID = UMaterialInstanceDynamic::Create(Material, Component);
	Component->DissolveMID->SetScalarParameterValue(TerMaterialDissolveComponentPrivate::AmountName, 1.0f);
	Component->DurationSeconds = Duration;
	Component->StartTime = Target->GetWorld()->GetTimeSeconds();
	Component->Finished = MoveTemp(OnFinished);

	TArray<AActor*> Actors;
	Target->GetAttachedActors(Actors, true, true);
	Actors.Add(Target);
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
			for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
			{
				FTerTransitionDitherSlot& Slot = Component->Slots.AddDefaulted_GetRef();
				Slot.Component = Mesh;
				Slot.Index = Index;
				Slot.Material = Mesh->GetMaterial(Index);
				Mesh->SetMaterial(Index, Component->DissolveMID);
			}
		}
	}
	Component->SetComponentTickEnabled(true);
	return Component;
}

void UTerMaterialDissolveComponent::TickComponent(
	float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float Alpha = FMath::Clamp(static_cast<float>((GetWorld()->GetTimeSeconds() - StartTime) / DurationSeconds), 0.0f, 1.0f);
	DissolveMID->SetScalarParameterValue(TerMaterialDissolveComponentPrivate::AmountName, 1.0f - Alpha);
	if (Alpha >= 1.0f)
	{
		Restore();
		FSimpleDelegate OnFinished = MoveTemp(Finished);
		DestroyComponent();
		OnFinished.ExecuteIfBound();
	}
}

void UTerMaterialDissolveComponent::Restore()
{
	for (const FTerTransitionDitherSlot& Slot : Slots)
	{
		UMeshComponent* Mesh = Slot.Component.Get();
		if (Mesh && Mesh->GetMaterial(Slot.Index) == DissolveMID)
		{
			Mesh->SetMaterial(Slot.Index, Slot.Material);
		}
	}
	Slots.Reset();
}

void UTerMaterialDissolveComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	Finished.Unbind();
	Restore();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}
