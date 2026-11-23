#include "World/DropPod/TerDropPod.h"

#include "Components/ActorComponent.h"
#include "Engine/World.h"
#include "GeometryCollection/GeometryCollectionActor.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"

bool ATerDropPod::PlayExplosionPresentation(UGeometryCollection* FracturedPod)
{
	if (!HasAuthority() || IsActorBeingDestroyed() || bExplosionPresentationPlayed ||
		(Phase != EAppearancePhase::Idle && Phase != EAppearancePhase::Finished) ||
		!IsValid(FracturedPod) || FracturedPod->IsEmpty())
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const FTransform PodTransform = GetActorTransform();
	AGeometryCollectionActor* Debris = World->SpawnActorDeferred<AGeometryCollectionActor>(
		AGeometryCollectionActor::StaticClass(), PodTransform, this, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Debris)
	{
		return false;
	}

	Debris->SetReplicates(false);
	Debris->SetActorTickEnabled(false);

	UGeometryCollectionComponent* Collection = Debris->GetGeometryCollectionComponent();
	Collection->EnableClustering = false;
	Collection->SetCollisionObjectType(ECC_PhysicsBody);
	Collection->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collection->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collection->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Collection->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Collection->SetCanEverAffectNavigation(false);
	Collection->SetRestCollection(FracturedPod);
	Debris->FinishSpawning(PodTransform);
	Collection->SetSimulatePhysics(true);
	if (!Collection->HasValidPhysicsState())
	{
		Debris->Destroy();
		return false;
	}

	constexpr float BurstRadius = 900.0f;
	constexpr float BurstSpeed = 1050.0f;
	constexpr float LiftSpeed = 180.0f;
	constexpr float SpinSpeed = 6.0f;
	const FVector BurstOrigin = PodTransform.TransformPosition(FVector(0.0, 0.0, 145.0)) - FVector(0.0, 0.0, 120.0);
	const TArray<FTransform> PieceTransforms = Collection->GetCurrentTransforms();
	for (int32 PieceIndex = 0; PieceIndex < PieceTransforms.Num(); ++PieceIndex)
	{
		const FVector PiecePosition = PodTransform.TransformPosition(PieceTransforms[PieceIndex].GetLocation());
		const FVector Offset = PiecePosition - BurstOrigin;
		const FVector Outward = Offset.GetSafeNormal2D(UE_SMALL_NUMBER, PodTransform.GetUnitAxis(EAxis::X));
		const float SpeedScale = 1.0f - 0.6f * FMath::Clamp(static_cast<float>(Offset.Size2D()) / BurstRadius, 0.0f, 1.0f);
		const FVector Velocity = Outward * (BurstSpeed * SpeedScale) + FVector::UpVector * LiftSpeed;
		const FVector SpinAxis = FVector::CrossProduct(FVector::UpVector, Outward);
		Collection->ApplyLinearVelocity(PieceIndex, Velocity);
		Collection->ApplyAngularVelocity(PieceIndex, SpinAxis * SpinSpeed);
	}

	bExplosionPresentationPlayed = true;
	ExplosionDebris = Debris;
	TInlineComponentArray<UActorComponent*> PodComponents(this);
	for (UActorComponent* Component : PodComponents)
	{
		Component->SetCanEverAffectNavigation(false);
	}

	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);
	return true;
}
