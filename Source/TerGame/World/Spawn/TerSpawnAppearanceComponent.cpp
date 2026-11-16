#include "World/Spawn/TerSpawnAppearanceComponent.h"

#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "World/Event/TerTransitionActorFilter.h"

UTerSpawnAppearanceComponent::UTerSpawnAppearanceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UTerSpawnAppearanceComponent* UTerSpawnAppearanceComponent::Create(
	AActor* Target, UMaterialInterface* Material, FSimpleDelegate OnFinished)
{
	if (TerTransitionActorFilter::IsExcluded(Target) || !Material || !Target->GetWorld())
	{
		return nullptr;
	}

	if (UTerSpawnAppearanceComponent* Running = Target->FindComponentByClass<UTerSpawnAppearanceComponent>())
	{
		Running->DestroyComponent();
	}

	UTerSpawnAppearanceComponent* Component = NewObject<UTerSpawnAppearanceComponent>(Target);
	Component->EffectMaterial = Material;
	Component->Finished = MoveTemp(OnFinished);
	Component->RegisterComponent();
	Component->GatherMeshes();
	return Component;
}

UTerSpawnAppearanceComponent* UTerSpawnAppearanceComponent::BeginDissolve(
	AActor* Target, UMaterialInterface* Material, float Duration,
	float RevealDuration, FSimpleDelegate OnFinished)
{
	if (!FMath::IsFinite(Duration) || Duration <= 0.0f
		|| !FMath::IsFinite(RevealDuration) || RevealDuration < 0.0f)
	{
		return nullptr;
	}

	UTerSpawnAppearanceComponent* Component = Create(Target, Material, MoveTemp(OnFinished));
	if (!Component)
	{
		return nullptr;
	}

	Component->RevealDurationSeconds = RevealDuration;
	for (const TWeakObjectPtr<UMeshComponent>& WeakMesh : Component->Meshes)
	{
		if (UMeshComponent* Mesh = WeakMesh.Get())
		{
			for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
			{
				FTerTransitionDitherSlot& Slot = Component->Slots.AddDefaulted_GetRef();
				Slot.Component = Mesh;
				Slot.Index = Index;
				Slot.Material = Mesh->GetMaterial(Index);
				Mesh->SetMaterial(Index, Material);
			}
		}
	}
	Component->SetTiming(Duration, true);
	Component->GetWorld()->GetTimerManager().SetTimer(
		Component->PhaseTimer, Component, &ThisClass::FinishDissolveStage, Duration);
	return Component;
}

UTerSpawnAppearanceComponent* UTerSpawnAppearanceComponent::BeginOverlay(
	AActor* Target, UMaterialInterface* OverlayMaterial, float Duration, FSimpleDelegate OnFinished)
{
	if (!FMath::IsFinite(Duration) || Duration <= 0.0f)
	{
		return nullptr;
	}

	UTerSpawnAppearanceComponent* Component = Create(Target, OverlayMaterial, MoveTemp(OnFinished));
	if (!Component)
	{
		return nullptr;
	}

	Component->ApplyOverlay();
	Component->GetWorld()->GetTimerManager().SetTimer(
		Component->PhaseTimer, Component, &ThisClass::Finish, Duration);
	return Component;
}

void UTerSpawnAppearanceComponent::GatherMeshes()
{
	TArray<AActor*> Actors;
	GetOwner()->GetAttachedActors(Actors, true, true);
	Actors.Add(GetOwner());
	for (AActor* Actor : Actors)
	{
		if (TerTransitionActorFilter::IsExcluded(Actor))
		{
			continue;
		}

		TArray<UMeshComponent*> ActorMeshes;
		Actor->GetComponents<UMeshComponent>(ActorMeshes);
		for (UMeshComponent* Mesh : ActorMeshes)
		{
			Meshes.Add(Mesh);
		}
	}
}

void UTerSpawnAppearanceComponent::SetTiming(float Duration, bool bAppear)
{
	const float StartTime = GetWorld()->GetTimeSeconds();
	for (const TWeakObjectPtr<UMeshComponent>& WeakMesh : Meshes)
	{
		if (UMeshComponent* Mesh = WeakMesh.Get())
		{
			Mesh->SetCustomPrimitiveDataFloat(StartTimeDataIndex, StartTime);
			Mesh->SetCustomPrimitiveDataFloat(DurationDataIndex, Duration);
			Mesh->SetCustomPrimitiveDataFloat(DirectionDataIndex, bAppear ? 1.0f : 0.0f);
		}
	}
}

void UTerSpawnAppearanceComponent::ApplyOverlay()
{
	for (const TWeakObjectPtr<UMeshComponent>& WeakMesh : Meshes)
	{
		if (UMeshComponent* Mesh = WeakMesh.Get())
		{
			FTerTransitionDitherSlot& Overlay = Overlays.AddDefaulted_GetRef();
			Overlay.Component = Mesh;
			Overlay.Material = Mesh->GetOverlayMaterial();
			Mesh->SetOverlayMaterial(EffectMaterial);
		}
	}
}

void UTerSpawnAppearanceComponent::FinishDissolveStage()
{
	RestoreSlots();
	if (RevealDurationSeconds > 0.0f)
	{
		// Install the full overlay in this call, before the restored surface can render alone.
		ApplyOverlay();
		SetTiming(RevealDurationSeconds, false);
		GetWorld()->GetTimerManager().SetTimer(
			PhaseTimer, this, &ThisClass::Finish, RevealDurationSeconds);
		return;
	}

	Finish();
}

void UTerSpawnAppearanceComponent::Finish()
{
	RestoreSlots();
	RestoreOverlays();
	FSimpleDelegate OnFinished = MoveTemp(Finished);
	DestroyComponent();
	OnFinished.ExecuteIfBound();
}

void UTerSpawnAppearanceComponent::RestoreSlots()
{
	for (const FTerTransitionDitherSlot& Slot : Slots)
	{
		UMeshComponent* Mesh = Slot.Component.Get();
		if (Mesh && Mesh->GetMaterial(Slot.Index) == EffectMaterial)
		{
			Mesh->SetMaterial(Slot.Index, Slot.Material);
		}
	}
	Slots.Reset();
}

void UTerSpawnAppearanceComponent::RestoreOverlays()
{
	for (const FTerTransitionDitherSlot& Overlay : Overlays)
	{
		UMeshComponent* Mesh = Overlay.Component.Get();
		if (Mesh && Mesh->GetOverlayMaterial() == EffectMaterial)
		{
			Mesh->SetOverlayMaterial(Overlay.Material);
		}
	}
	Overlays.Reset();
}

void UTerSpawnAppearanceComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	Finished.Unbind();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PhaseTimer);
	}
	RestoreSlots();
	RestoreOverlays();
	Meshes.Reset();
	EffectMaterial = nullptr;
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}
