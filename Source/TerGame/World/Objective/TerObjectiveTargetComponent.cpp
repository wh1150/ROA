#include "World/Objective/TerObjectiveTargetComponent.h"

#include "Engine/World.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/Pawn.h"
#include "Physics/TerPhysics.h"
#include "World/Objective/TerObjectiveTags.h"
#include "World/Objective/TerObjectiveTargetMessages.h"
#include "World/Objective/TerObjectiveTargetRegistry.h"
#include "World/Spawn/TerEnemySpawner.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

UTerObjectiveTargetComponent::UTerObjectiveTargetComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	InitBoxExtent(FVector(100.0));
	SetCollisionProfileName(TEXT("Trigger"));
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(true);
	SetCanEverAffectNavigation(false);
}

void UTerObjectiveTargetComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner()->HasAuthority() || !GetWorld()->IsGameWorld() || TargetId.IsNone())
	{
		return;
	}
	OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);
	SetCollisionEnabled(bDetectReach ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	Spawner = Cast<ATerEnemySpawner>(GetOwner());
	if (Spawner.IsValid())
	{
		Spawner->OnSpawnedEnemyDefeated.AddDynamic(this, &ThisClass::HandleSpawnedEnemyDefeated);
	}
	GetWorld()->GetSubsystem<UTerObjectiveTargetRegistry>()->RegisterTarget(this);
}

void UTerObjectiveTargetComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	OnComponentBeginOverlap.RemoveDynamic(this, &ThisClass::HandleBeginOverlap);
	if (Spawner.IsValid())
	{
		Spawner->OnSpawnedEnemyDefeated.RemoveDynamic(this, &ThisClass::HandleSpawnedEnemyDefeated);
	}
	Spawner.Reset();
	if (UTerObjectiveTargetRegistry* Registry = GetWorld()->GetSubsystem<UTerObjectiveTargetRegistry>())
	{
		Registry->UnregisterTarget(this);
	}
	Super::EndPlay(EndPlayReason);
}

TArray<FName> UTerObjectiveTargetComponent::GetTargetIds(const AActor* Actor)
{
	TArray<FName> Result;
	if (Actor)
	{
		const TInlineComponentArray<UTerObjectiveTargetComponent*> Components(Actor);
		for (const UTerObjectiveTargetComponent* Component : Components)
		{
			if (!Component->TargetId.IsNone())
			{
				Result.AddUnique(Component->TargetId);
			}
		}
	}
	return Result;
}

void UTerObjectiveTargetComponent::NotifyInteractionCompleted(APawn* PlayerPawn, const TArray<FName>& TargetIds)
{
	if (!IsValid(PlayerPawn) || !PlayerPawn->HasAuthority() || !PlayerPawn->IsPlayerControlled()
		|| !UGameplayMessageSubsystem::HasInstance(PlayerPawn))
	{
		return;
	}
	for (FName Id : TargetIds)
	{
		FTerObjectiveTargetSignalMessage Message;
		Message.TargetId = Id;
		Message.Source = ETerObjectiveSignalSource::InteractionCompleted;
		Message.PlayerPawn = PlayerPawn;
		Message.World = PlayerPawn->GetWorld();
		UGameplayMessageSubsystem::Get(PlayerPawn).BroadcastMessage(TerObjectiveTags::TargetSignal, Message);
	}
}

void UTerObjectiveTargetComponent::HandleBeginOverlap(UPrimitiveComponent* Component, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 BodyIndex, bool bFromSweep, const FHitResult& Hit)
{
	APawn* Pawn = Cast<APawn>(OtherActor);
	if (!GetOwner()->HasAuthority() || !bDetectReach || !IsValid(Pawn) || !Pawn->IsPlayerControlled()
		|| OtherComponent != Pawn->GetRootComponent() || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	FTerObjectiveTargetSignalMessage Message;
	Message.TargetId = TargetId;
	Message.Source = ETerObjectiveSignalSource::TargetReached;
	Message.PlayerPawn = Pawn;
	Message.World = GetWorld();
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerObjectiveTags::TargetSignal, Message);
}

void UTerObjectiveTargetComponent::HandleSpawnedEnemyDefeated(APawn* Enemy)
{
	if (!GetOwner()->HasAuthority() || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	FTerObjectiveTargetSignalMessage Message;
	Message.TargetId = TargetId;
	Message.Source = ETerObjectiveSignalSource::SpawnedEnemyDefeated;
	Message.World = GetWorld();
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerObjectiveTags::TargetSignal, Message);
}

#if WITH_EDITOR
EDataValidationResult UTerObjectiveTargetComponent::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);
	if (!IsTemplate() && TargetId.IsNone())
	{
		Context.AddWarning(FText::FromString(TEXT("Objective target requires a TargetId.")));
	}
	if (GetOwner() && !TargetId.IsNone())
	{
		const TInlineComponentArray<UTerObjectiveTargetComponent*> Components(GetOwner());
		for (const UTerObjectiveTargetComponent* Component : Components)
		{
			if (Component != this && Component->TargetId == TargetId)
			{
				Context.AddWarning(FText::FromString(TEXT("Use only one Objective Target component with the same TargetId on an actor.")));
				break;
			}
		}
	}
	return Result;
}
#endif
