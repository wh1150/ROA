#include "Sound/TerMusicRegion.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Physics/TerPhysics.h"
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

bool ATerMusicRegion::IsMusicBounds(const UPrimitiveComponent* Component) const
{
	static const FName MusicBoundsTag(TEXT("MusicBounds"));
	return MusicRegions.IsValid()
		&& (Component == Bounds || (Cast<UBoxComponent>(Component) && Component->ComponentHasTag(MusicBoundsTag)));
}

void ATerMusicRegion::BeginPlay()
{
	Super::BeginPlay();
	if ((Music.IsNull() && !bSuppressCombatMusic) || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UTerMusicRegionSubsystem* Regions = GetWorld()->GetSubsystem<UTerMusicRegionSubsystem>();
	if (!Regions)
	{
		return;
	}
	MusicRegions = Regions;
	for (UBoxComponent* Box : TInlineComponentArray<UBoxComponent*>(this))
	{
		if (IsMusicBounds(Box))
		{
			Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Box->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::OnBoundsBeginOverlap);
			Box->OnComponentEndOverlap.AddUniqueDynamic(this, &ThisClass::OnBoundsEndOverlap);
			Box->SetCollisionObjectType(ECC_WorldDynamic);
			Box->SetCollisionResponseToAllChannels(ECR_Ignore);
			Box->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
			Box->SetGenerateOverlapEvents(true);
			Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		}
	}
	Regions->QueueRefresh();
}

void ATerMusicRegion::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UTerMusicRegionSubsystem* Regions = MusicRegions.Get())
	{
		MusicRegions.Reset();
		Regions->QueueRefresh();
	}
	Super::EndPlay(EndPlayReason);
}

void ATerMusicRegion::OnBoundsBeginOverlap(UPrimitiveComponent* Component, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& Hit)
{
	if (UTerMusicRegionSubsystem* Regions = MusicRegions.Get())
	{
		Regions->NotifyOverlap(OtherActor);
	}
}

void ATerMusicRegion::OnBoundsEndOverlap(UPrimitiveComponent* Component, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex)
{
	if (UTerMusicRegionSubsystem* Regions = MusicRegions.Get())
	{
		Regions->NotifyOverlap(OtherActor);
	}
}
