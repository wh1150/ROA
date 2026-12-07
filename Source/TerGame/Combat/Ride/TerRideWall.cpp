#include "Combat/Ride/TerRideWall.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/BlockingVolume.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Physics/TerPhysics.h"

bool TerRideWall::Sweep(const UWorld& World, const FVector& Start, const FVector& End,
	const FCollisionShape& Shape, FHitResult& Hit)
{
	const FVector Delta = End - Start;
	if (Delta.IsNearlyZero()) return false;

	static const FCollisionObjectQueryParams Objects = []()
	{
		FCollisionObjectQueryParams Params;
		for (ECollisionChannel Channel : { ECC_WorldStatic, ECC_WorldDynamic, TerObjectType::Obstacle, TerObjectType::ArenaBarrier })
		{
			Params.AddObjectTypesToQuery(Channel);
		}
		return Params;
	}();

	TArray<FHitResult> Hits;
	World.SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, Objects, Shape,
		FCollisionQueryParams(SCENE_QUERY_STAT(DroneRideWall), false));
	bool bBlocked = false;
	for (const FHitResult& Candidate : Hits)
	{
		const UPrimitiveComponent* Part = Candidate.GetComponent();
		if (!Part || Part->GetCollisionResponseToChannel(TerObjectType::Player) != ECR_Block) continue;
		const ECollisionChannel ObjectType = Part->GetCollisionObjectType();
		const bool bStaticGeometry = ObjectType == ECC_WorldStatic || Part->Mobility == EComponentMobility::Static;
		if (!bStaticGeometry && ObjectType != TerObjectType::ArenaBarrier &&
			!Part->IsA<UBoxComponent>() && !Cast<ABlockingVolume>(Candidate.GetActor())) continue;
		if (Candidate.bStartPenetrating && FVector::DotProduct(Delta, Candidate.Normal) >= 0.0) continue;
		if (!bBlocked || Candidate.Time < Hit.Time)
		{
			Hit = Candidate;
			bBlocked = true;
		}
	}
	return bBlocked;
}

bool TerRideWall::SweepRider(const ACharacter& Rider, const FVector& End, FHitResult& Hit)
{
	const UCapsuleComponent* Capsule = Rider.GetCapsuleComponent();
	return Sweep(*Rider.GetWorld(), Rider.GetActorLocation(), End,
		FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight()), Hit);
}
