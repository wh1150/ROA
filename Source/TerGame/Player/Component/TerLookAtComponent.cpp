#include "Player/Component/TerLookAtComponent.h"

#include "Character/TerCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Player/Component/TerLookAtSourceComponent.h"

UTerLookAtComponent::UTerLookAtComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerLookAtComponent::BeginPlay()
{
	Super::BeginPlay();

	if (const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner()))
	{
		TArray<UPrimitiveComponent*> Overlaps;
		Character->GetCapsuleComponent()->GetOverlappingComponents(Overlaps);
		for (UPrimitiveComponent* Overlap : Overlaps)
		{
			if (UTerLookAtSourceComponent* Source = Cast<UTerLookAtSourceComponent>(Overlap))
			{
				RegisterSource(Source);
			}
		}
	}
}

void UTerLookAtComponent::RegisterSource(UTerLookAtSourceComponent* Source)
{
	if (IsValid(Source) && Source->GetOwner() != GetOwner())
	{
		Sources.AddUnique(TWeakObjectPtr<UTerLookAtSourceComponent>(Source));
	}
}

void UTerLookAtComponent::UnregisterSource(UTerLookAtSourceComponent* Source)
{
	Sources.Remove(TWeakObjectPtr<UTerLookAtSourceComponent>(Source));
	if (CurrentSource.Get() == Source)
	{
		CurrentSource.Reset();
	}
}

AActor* UTerLookAtComponent::GetLookAtTarget() const
{
	return IsLookAtActive() ? CurrentSource->GetOwner() : nullptr;
}

bool UTerLookAtComponent::IsLookAtActive() const
{
	return CurrentSource.IsValid() && IsValid(CurrentSource->GetOwner());
}

FVector UTerLookAtComponent::GetLookAtLocation() const
{
	return IsLookAtActive() ? CurrentSource->GetLookAtLocation() : FVector::ZeroVector;
}

void UTerLookAtComponent::UpdateTarget(FRotator RootRotation)
{
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	if (!Character)
	{
		CurrentSource.Reset();
		return;
	}

	Sources.RemoveAll([Character](const TWeakObjectPtr<UTerLookAtSourceComponent>& Source)
	{
		return !Source.IsValid() || !IsValid(Source->GetOwner())
			|| !Source->IsOverlappingComponent(Character->GetCapsuleComponent());
	});

	// Keep the current source first so equal priority and distance do not switch targets.
	const int32 CurrentIndex = Sources.IndexOfByKey(CurrentSource);
	if (CurrentIndex != INDEX_NONE)
	{
		Sources.Swap(0, CurrentIndex);
	}

	UTerLookAtSourceComponent* BestSource = nullptr;
	double BestDistanceSquared = TNumericLimits<double>::Max();
	const FVector Origin = Character->GetPawnViewLocation();

	for (const TWeakObjectPtr<UTerLookAtSourceComponent>& Source : Sources)
	{
		const FVector Direction = Source->GetLookAtLocation() - Origin;
		const double DistanceSquared = Direction.SizeSquared();
		if (Direction.IsNearlyZero() || DistanceSquared > FMath::Square(MaxDistance))
		{
			continue;
		}

		const FRotator TargetRotation = Direction.Rotation();
		const FRotator RelativeRotation = (TargetRotation - RootRotation).GetNormalized();
		if (FMath::Abs(RelativeRotation.Yaw) > MaxYaw || FMath::Abs(RelativeRotation.Pitch) > MaxPitch)
		{
			continue;
		}

		if (!BestSource || Source->Priority > BestSource->Priority
			|| (Source->Priority == BestSource->Priority && DistanceSquared < BestDistanceSquared))
		{
			BestSource = Source.Get();
			BestDistanceSquared = DistanceSquared;
			LookAtRotation = TargetRotation;
			LookAtAimOffset = FVector2D(RelativeRotation.Yaw, RelativeRotation.Pitch);
		}
	}

	CurrentSource = BestSource;
}
