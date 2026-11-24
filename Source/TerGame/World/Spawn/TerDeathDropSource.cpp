#include "World/Spawn/TerDeathDropSource.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Items/World/TerItemPickupActor.h"
#include "World/Spawn/TerEnemySpawner.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDeathDropSource)

ATerItemPickupActor* ReleaseDeathDrop(AActor* Source, USceneComponent* AnchorComponent, FName SocketName)
{
	if (!IsValid(Source) || !Source->HasAuthority() || Source->IsActorBeingDestroyed())
	{
		return nullptr;
	}

	ITerDeathDropSource* DropSource = Cast<ITerDeathDropSource>(Source);
	if (!DropSource)
	{
		return nullptr;
	}

	FTerPendingDrop Drop = DropSource->ConsumePendingDrop();
	if (Drop.Items.IsEmpty())
	{
		return nullptr;
	}

	FGuid SpawnerId;
	uint64 SnapshotGeneration = 0;
	TSet<FPrimaryAssetId> ReleasedItems;
	if (ATerEnemySpawner* Spawner = Drop.Spawner.Get())
	{
		ReleasedItems = Spawner->BeginDeathDropRelease(Source, SpawnerId, SnapshotGeneration);
	}

	const TWeakObjectPtr<USceneComponent> WeakAnchor = AnchorComponent;
	const TWeakObjectPtr<UWorld> World = Source->GetWorld();
	const bool bAttach = IsValid(AnchorComponent) && (SocketName.IsNone() || AnchorComponent->DoesSocketExist(SocketName));
	ATerItemPickupActor* Pickup = nullptr;
	if (bAttach)
	{
		const FTransform SocketTransform = AnchorComponent->GetSocketTransform(SocketName);
		if (!SocketTransform.ContainsNaN())
		{
			Pickup = ATerItemPickupActor::SpawnPickup(Source, Drop.PickupClass, Drop.Items,
				FTransform(SocketTransform.GetRotation(), SocketTransform.GetLocation()));
		}
	}

	const FTransform DeathTransform(Drop.DeathTransform.GetRotation(), Drop.DeathTransform.GetLocation());
	if (Pickup)
	{
		AnchorComponent = WeakAnchor.Get();
		if (!AnchorComponent || (AnchorComponent->GetOwner() && AnchorComponent->GetOwner()->IsActorBeingDestroyed())
			|| (!SocketName.IsNone() && !AnchorComponent->DoesSocketExist(SocketName))
			|| !Pickup->AttachToComponent(AnchorComponent, FAttachmentTransformRules::KeepWorldTransform, SocketName))
		{
			Pickup->SetActorTransform(DeathTransform, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	else if (UWorld* SpawnWorld = World.Get(); SpawnWorld && !SpawnWorld->bIsTearingDown)
	{
		Pickup = ATerItemPickupActor::SpawnPickup(SpawnWorld, Drop.PickupClass, Drop.Items, DeathTransform);
	}

	if (!ReleasedItems.IsEmpty())
	{
		if (ATerEnemySpawner* Spawner = Drop.Spawner.Get())
		{
			Spawner->FinishDeathDropRelease(ReleasedItems, SpawnerId, SnapshotGeneration, IsValid(Pickup));
		}
	}

	return IsValid(Pickup) ? Pickup : nullptr;
}
