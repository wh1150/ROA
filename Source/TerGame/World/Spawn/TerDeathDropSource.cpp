#include "World/Spawn/TerDeathDropSource.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Items/World/TerItemPickupActor.h"
#include "World/Spawn/TerEnemySpawner.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDeathDropSource)

namespace TerDeathDropSourcePrivate
{
	constexpr double GroundSearchStartHeight = 25.0;
	constexpr double GroundSearchDepth = 1000.0;

	FTransform ResolveGroundedDropTransform(
		const UWorld* World, const FTransform& DeathTransform, const AActor* Source, const AActor* Pickup)
	{
		FTransform DropTransform(DeathTransform.GetRotation(), DeathTransform.GetLocation());
		if (!World || World->bIsTearingDown || DropTransform.ContainsNaN())
		{
			return DropTransform;
		}

		FCollisionQueryParams Query(SCENE_QUERY_STAT(TerDeathDropGround), false, Source);
		Query.AddIgnoredActor(Pickup);

		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);

		const FVector Location = DropTransform.GetLocation();
		const FVector Start = Location + FVector::UpVector * GroundSearchStartHeight;
		const FVector End = Location - FVector::UpVector * GroundSearchDepth;
		TArray<FHitResult> Hits;
		World->LineTraceMultiByObjectType(Hits, Start, End, Objects, Query);
		for (const FHitResult& Hit : Hits)
		{
			const AActor* HitActor = Hit.GetActor();
			const UPrimitiveComponent* HitComponent = Hit.GetComponent();
			if (!IsValid(HitActor) || !IsValid(HitComponent) || Hit.bStartPenetrating
				|| Hit.ImpactNormal.Z <= UE_KINDA_SMALL_NUMBER
				|| HitActor->IsA<APawn>() || HitActor->IsA<ATerItemPickupActor>()
				|| HitComponent->IsSimulatingPhysics(Hit.BoneName)
				|| HitComponent->GetCollisionResponseToChannel(ECC_Visibility) != ECR_Block)
			{
				continue;
			}

			DropTransform.SetLocation(Hit.ImpactPoint);
			break;
		}

		return DropTransform;
	}
}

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

	if (Pickup)
	{
		AnchorComponent = WeakAnchor.Get();
		if (!AnchorComponent || (AnchorComponent->GetOwner() && AnchorComponent->GetOwner()->IsActorBeingDestroyed())
			|| (!SocketName.IsNone() && !AnchorComponent->DoesSocketExist(SocketName))
			|| !Pickup->AttachToComponent(AnchorComponent, FAttachmentTransformRules::KeepWorldTransform, SocketName))
		{
			const FTransform DropTransform = TerDeathDropSourcePrivate::ResolveGroundedDropTransform(
				World.Get(), Drop.DeathTransform, Source, Pickup);
			Pickup->SetActorTransform(DropTransform, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	else if (UWorld* SpawnWorld = World.Get(); SpawnWorld && !SpawnWorld->bIsTearingDown)
	{
		const FTransform DropTransform = TerDeathDropSourcePrivate::ResolveGroundedDropTransform(
			SpawnWorld, Drop.DeathTransform, Source, nullptr);
		Pickup = ATerItemPickupActor::SpawnPickup(SpawnWorld, Drop.PickupClass, Drop.Items, DropTransform);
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
