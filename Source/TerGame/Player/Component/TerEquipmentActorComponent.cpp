#include "Player/Component/TerEquipmentActorComponent.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Items/Equipment/TerEquipmentActorRegistry.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "TerLogChannels.h"

UTerEquipmentActorComponent::UTerEquipmentActorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerEquipmentActorComponent::InitializeWithEquipmentManager(UTerEquipmentManagerComponent* Manager)
{
	if (EquipmentManager.Get() != Manager)
	{
		Uninitialize();
		EquipmentManager = Manager;
		if (Manager)
		{
			ChangedHandle = Manager->OnEquipmentActorsChanged.AddUObject(this, &ThisClass::RefreshEquipmentActors);
		}
	}
	RefreshEquipmentActors();
}

void UTerEquipmentActorComponent::Uninitialize()
{
	if (UTerEquipmentManagerComponent* Manager = EquipmentManager.Get())
	{
		Manager->OnEquipmentActorsChanged.Remove(ChangedHandle);
	}
	EquipmentManager.Reset();
	ChangedHandle.Reset();
}

AActor* UTerEquipmentActorComponent::FindEquipmentActor(const FGameplayTag ActorTag) const
{
	const TObjectPtr<AActor>* Actor = SpawnedActors.Find(ActorTag);
	return Actor && IsValid(*Actor) ? Actor->Get() : nullptr;
}

void UTerEquipmentActorComponent::BeginPlay()
{
	Super::BeginPlay();
	RefreshEquipmentActors();
}

void UTerEquipmentActorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Uninitialize();
	DestroyAllEquipmentActors();
	Super::EndPlay(EndPlayReason);
}

void UTerEquipmentActorComponent::RefreshEquipmentActors()
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasActorBegunPlay())
	{
		return;
	}
	const UTerEquipmentManagerComponent* Manager = EquipmentManager.Get();
	const FGameplayTagContainer Required = Manager ? Manager->GetRequiredEquipmentActors() : FGameplayTagContainer();
	for (auto It = SpawnedActors.CreateIterator(); It; ++It)
	{
		if (!IsValid(It->Value) || !Required.HasTagExact(It->Key))
		{
			if (IsValid(It->Value))
			{
				It->Value->Destroy();
			}
			It.RemoveCurrent();
		}
	}
	const UTerEquipmentActorRegistry* Registry = Manager ? Manager->EquipmentActorRegistry.Get() : nullptr;
	for (const FGameplayTag& Tag : Required)
	{
		if (SpawnedActors.Contains(Tag))
		{
			continue;
		}
		const TSubclassOf<AActor> ActorClass = Registry ? Registry->LoadActorClass(Tag) : nullptr;
		if (!ActorClass)
		{
			UE_LOG(LogTer, Warning, TEXT("Equipment actor '%s' is required but has no class in the equipment actor registry."), *Tag.ToString());
			continue;
		}
		AActor* Actor = GetWorld()->SpawnActorDeferred<AActor>(ActorClass, Owner->GetActorTransform(), Owner,
			Cast<APawn>(Owner), ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Actor)
		{
			Actor->SetFlags(RF_Transient);
			Actor->FinishSpawning(Owner->GetActorTransform());
			SpawnedActors.Add(Tag, Actor);
		}
	}
}

void UTerEquipmentActorComponent::DestroyAllEquipmentActors()
{
	for (const TPair<FGameplayTag, TObjectPtr<AActor>>& Pair : SpawnedActors)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->Destroy();
		}
	}
	SpawnedActors.Reset();
}
