#include "Suget/Scan/TerScannableComponent.h"

#include "GameFramework/Actor.h"
#include "Components/MeshComponent.h"

UTerScannableComponent::UTerScannableComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FVector UTerScannableComponent::GetScanWorldLocation() const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->GetActorTransform().TransformPosition(MarkerOffset) : FVector::ZeroVector;
}

void UTerScannableComponent::SetScannableInfo(const FText& DisplayName, const FText& Description)
{
	ScannableInfo.DisplayName = DisplayName;
	ScannableInfo.Description = Description;
}

void UTerScannableComponent::SetOutlineColor(const FLinearColor& Color)
{
	OutlineColor = Color;
}

FVector UTerScannableComponent::GetMarkerWorldLocation() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return FVector::ZeroVector;
	}
	FBox Bounds(ForceInit);
	TInlineComponentArray<UMeshComponent*> Meshes(Owner);
	for (const UMeshComponent* Mesh : Meshes)
	{
		if (Mesh->IsVisible())
		{
			Bounds += Mesh->Bounds.GetBox();
		}
	}
	const FVector Origin = Bounds.IsValid ? Bounds.GetCenter() : Owner->GetActorLocation();
	const FVector Extent = Bounds.IsValid ? Bounds.GetExtent() : FVector::ZeroVector;
	return FVector(Origin.X, Origin.Y, Origin.Z + Extent.Z + 30.0f) +
		Owner->GetActorTransform().TransformVector(MarkerOffset);
}
