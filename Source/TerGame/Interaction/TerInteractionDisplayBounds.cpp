#include "Interaction/TerInteractionDisplayBounds.h"

#include "Components/MeshComponent.h"
#include "GameFramework/Actor.h"

FBox GetInteractionDisplayBounds(const AActor& Target)
{
	FBox Bounds(ForceInit);
	if (!Target.IsHidden())
	{
		TInlineComponentArray<UMeshComponent*> Meshes(&Target);
		for (const UMeshComponent* Mesh : Meshes)
		{
			if (Mesh->IsRegistered() && Mesh->IsVisible() && Mesh->Bounds.SphereRadius > 0.0)
			{
				Bounds += Mesh->Bounds.GetBox();
			}
		}
	}

	if (!Bounds.IsValid)
	{
		const FVector Origin = Target.GetActorLocation();
		Bounds = FBox(Origin, Origin);
	}

	return Bounds;
}
