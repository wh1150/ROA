#include "Sound/TerMusicRegion.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Sound/TerMusicRegionSubsystem.h"
#include "Sound/SoundBase.h"

ATerMusicRegion::ATerMusicRegion()
{
	PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITOR
	SetIsSpatiallyLoaded(false);
#endif
	Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
	SetRootComponent(Bounds);
	Bounds->InitBoxExtent(FVector(1000.0, 1000.0, 500.0));
	Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bounds->SetGenerateOverlapEvents(false);
	Bounds->SetCanEverAffectNavigation(false);
}

bool ATerMusicRegion::ContainsLocation(const FVector& Location) const
{
	const FVector Local = Bounds->GetComponentTransform().InverseTransformPosition(Location).GetAbs();
	const FVector Extent = Bounds->GetUnscaledBoxExtent();
	return Local.X <= Extent.X && Local.Y <= Extent.Y && Local.Z <= Extent.Z;
}

void ATerMusicRegion::BeginPlay()
{
	Super::BeginPlay();
	if (UTerMusicRegionSubsystem* Regions = GetWorld()->GetSubsystem<UTerMusicRegionSubsystem>())
	{
		Regions->RegisterRegion(this);
	}
}

void ATerMusicRegion::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UTerMusicRegionSubsystem* Regions = GetWorld()->GetSubsystem<UTerMusicRegionSubsystem>())
	{
		Regions->UnregisterRegion(this);
	}
	Super::EndPlay(EndPlayReason);
}
