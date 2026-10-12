#include "Player/Component/TerLookAtSourceComponent.h"

#include "Character/TerCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Physics/TerPhysics.h"
#include "Player/Component/TerLookAtComponent.h"

UTerLookAtSourceComponent::UTerLookAtSourceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	InitSphereRadius(500.0f);
	SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetCollisionObjectType(ECC_WorldDynamic);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
	SetGenerateOverlapEvents(true);
	SetCanEverAffectNavigation(false);
	OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);
	OnComponentEndOverlap.AddDynamic(this, &ThisClass::HandleEndOverlap);
}

void UTerLookAtSourceComponent::BeginPlay()
{
	Super::BeginPlay();

	TArray<UPrimitiveComponent*> Overlaps;
	GetOverlappingComponents(Overlaps);
	for (UPrimitiveComponent* Overlap : Overlaps)
	{
		HandleBeginOverlap(this, Overlap->GetOwner(), Overlap, INDEX_NONE, false, FHitResult());
	}
}

void UTerLookAtSourceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	TArray<UPrimitiveComponent*> Overlaps;
	GetOverlappingComponents(Overlaps);
	for (UPrimitiveComponent* Overlap : Overlaps)
	{
		HandleEndOverlap(this, Overlap->GetOwner(), Overlap, INDEX_NONE);
	}

	Super::EndPlay(EndPlayReason);
}

void UTerLookAtSourceComponent::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (const ATerCharacter* Character = Cast<ATerCharacter>(OtherActor);
		Character && OtherComp == Character->GetCapsuleComponent())
	{
		Character->GetLookAtComponent()->RegisterSource(this);
	}
}

void UTerLookAtSourceComponent::HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (const ATerCharacter* Character = Cast<ATerCharacter>(OtherActor);
		Character && OtherComp == Character->GetCapsuleComponent())
	{
		Character->GetLookAtComponent()->UnregisterSource(this);
	}
}
