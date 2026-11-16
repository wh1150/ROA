#include "World/Objective/TerObjectiveTargetComponent.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Physics/TerPhysics.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "World/Objective/TerObjectiveTargetRegistry.h"

UTerObjectiveTargetComponent::UTerObjectiveTargetComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
	InitBoxExtent(FVector(100.0f));
}

void UTerObjectiveTargetComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UTerObjectiveTargetRegistry* Registry = GetWorld()->GetSubsystem<UTerObjectiveTargetRegistry>())
	{
		Registry->RegisterTarget(this);
	}
	if (bDetectReach && GetOwner()->HasAuthority())
	{
		OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::HandleBeginOverlap);
		SetGenerateOverlapEvents(true);
		SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
}

void UTerObjectiveTargetComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	OnComponentBeginOverlap.RemoveDynamic(this, &ThisClass::HandleBeginOverlap);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	if (UTerObjectiveTargetRegistry* Registry = GetWorld()->GetSubsystem<UTerObjectiveTargetRegistry>())
	{
		Registry->UnregisterTarget(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UTerObjectiveTargetComponent::GatherTargetIds(const AActor* Target, TSet<FName>& OutTargetIds)
{
	if (!Target)
	{
		return;
	}
	const AActor* Actors[] =
	{
		Target,
		Target->GetOwner()
	};
	for (const AActor* Actor : Actors)
	{
		if (!Actor)
		{
			continue;
		}
		TInlineComponentArray<UTerObjectiveTargetComponent*> Components(Actor);
		for (const UTerObjectiveTargetComponent* Component : Components)
		{
			if (Component && !Component->TargetId.IsNone())
			{
				OutTargetIds.Add(Component->TargetId);
			}
		}
	}
}

void UTerObjectiveTargetComponent::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	APawn* Player = Cast<APawn>(OtherActor);
	if (!bDetectReach || !GetOwner()->HasAuthority() || !Player || !Player->IsPlayerControlled()
		|| OtherComp != Player->GetRootComponent())
	{
		return;
	}
	FGameplayEventData Event;
	Event.Target = GetOwner();
	Event.Instigator = Player;
	UTerPlayerEventLibrary::SendPlayerGameplayEvent(Player, TerPlayerEventTags::Location_Reached, Event);
}
