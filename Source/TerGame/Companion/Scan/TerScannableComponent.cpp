#include "Companion/Scan/TerScannableComponent.h"

#include "GameFramework/Actor.h"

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
