#include "World/Breakable/TerBreakableActor.h"

#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "GeometryCollection/GeometryCollectionActor.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Physics/TerPhysics.h"
#include "Sound/SoundBase.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

namespace TerBreakableActorPrivate
{
	const FName DissolveStartTimeParameter(TEXT("DissolveStartTime"));
	const FName DissolveDurationParameter(TEXT("DissolveDuration"));

	FVector GetAttackDirection(const FTerCombatHitRequest& Request)
	{
		const FGameplayEffectSpecHandle& Spec = Request.DamageSpec.IsValid()
			? Request.DamageSpec : Request.PoiseDamageSpec;
		if (!Spec.IsValid())
		{
			return FVector::ZeroVector;
		}

		const FTerGameplayEffectContext* Context = FTerGameplayEffectContext::Extract(Spec.Data->GetContext());
		const FTerCombatHitData* HitData = Context ? Context->GetCombatHitData() : nullptr;
		return HitData ? HitData->GetAttackDirection().GetSafeNormal2D() : FVector::ZeroVector;
	}

	void SetDissolveParameters(UGeometryCollectionComponent& Collection, float StartTime, float Duration)
	{
		for (int32 MaterialIndex = 0; MaterialIndex < Collection.GetNumMaterials(); ++MaterialIndex)
		{
			const UMaterialInterface* Material = Collection.GetMaterial(MaterialIndex);
			float UnusedValue = 0.0f;
			if (!Material
				|| !Material->GetScalarParameterValue(FMaterialParameterInfo(DissolveStartTimeParameter), UnusedValue)
				|| !Material->GetScalarParameterValue(FMaterialParameterInfo(DissolveDurationParameter), UnusedValue))
			{
				continue;
			}

			if (UMaterialInstanceDynamic* DynamicMaterial = Collection.CreateDynamicMaterialInstance(MaterialIndex))
			{
				DynamicMaterial->SetScalarParameterValue(DissolveStartTimeParameter, StartTime);
				DynamicMaterial->SetScalarParameterValue(DissolveDurationParameter, Duration);
			}
		}
	}
}

ATerBreakableActor::ATerBreakableActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionProfileName(TerCollisionProfile::Breakable);
	Mesh->SetGenerateOverlapEvents(false);
}

void ATerBreakableActor::BeginPlay()
{
	if (bBroken)
	{
		RestoreIntact();
	}

	Super::BeginPlay();

	if (HasAuthority() && !IsActorBeingDestroyed() && UGameplayMessageSubsystem::HasInstance(this))
	{
		ResetListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerWorldResetMessage>(
			TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
	}
}

void ATerBreakableActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetListener.Unregister();
	DestroyDebris();
	Super::EndPlay(EndPlayReason);
}

bool ATerBreakableActor::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	if (!HasAuthority() || bBroken || Request.bArmorOnly || IsActorBeingDestroyed())
	{
		return false;
	}

	bBroken = true;
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);

	if (UWorld* World = GetWorld())
	{
		const FTransform MeshTransform = Mesh->GetComponentTransform();
		const FVector AttackDirection = TerBreakableActorPrivate::GetAttackDirection(Request);
		SpawnDebris(*World, MeshTransform, AttackDirection);

		if (World->GetNetMode() != NM_DedicatedServer)
		{
			if (BreakSound)
			{
				UGameplayStatics::PlaySoundAtLocation(World, BreakSound, MeshTransform.GetLocation());
			}
			if (BreakVFX)
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(
					World, BreakVFX, MeshTransform.GetLocation(), MeshTransform.Rotator());
			}
		}
	}

	return true;
}

void ATerBreakableActor::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World == GetWorld() && bBroken)
	{
		RestoreIntact();
	}
}

void ATerBreakableActor::RestoreIntact()
{
	DestroyDebris();
	bBroken = false;
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
}

void ATerBreakableActor::DestroyDebris()
{
	AGeometryCollectionActor* Debris = SpawnedDebris.Get();
	SpawnedDebris.Reset();
	if (Debris)
	{
		Debris->Destroy();
	}
}

void ATerBreakableActor::SpawnDebris(UWorld& World, const FTransform& MeshTransform, const FVector& AttackDirection)
{
	TArray<UGeometryCollection*, TInlineAllocator<4>> ValidVariants;
	for (UGeometryCollection* Variant : FracturedVariants)
	{
		if (IsValid(Variant) && !Variant->IsEmpty())
		{
			ValidVariants.Add(Variant);
		}
	}
	if (ValidVariants.IsEmpty())
	{
		return;
	}

	const float Lifetime = FMath::Max(0.0f, DebrisLifetime);
	const float DissolveDuration = FMath::Max(0.0f, DebrisDissolveDuration);
	if (Lifetime + DissolveDuration <= 0.0f)
	{
		return;
	}

	UGeometryCollection* Variant = ValidVariants[FMath::RandHelper(ValidVariants.Num())];
	AGeometryCollectionActor* Debris = World.SpawnActorDeferred<AGeometryCollectionActor>(
		AGeometryCollectionActor::StaticClass(), MeshTransform, this, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Debris)
	{
		return;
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
	Collection->SetRestCollection(Variant);
	Debris->FinishSpawning(MeshTransform);
	Collection->SetSimulatePhysics(true);
	if (!Collection->HasValidPhysicsState())
	{
		Debris->Destroy();
		return;
	}

	const bool bDirectionalHit = !AttackDirection.IsNearlyZero();
	const FVector FallbackOutward = MeshTransform.GetUnitAxis(EAxis::X).GetSafeNormal2D(
		UE_SMALL_NUMBER, FVector::ForwardVector);
	const TArray<FTransform> PieceTransforms = Collection->GetCurrentTransforms();
	FVector PieceCenter = FVector::ZeroVector;
	for (const FTransform& PieceTransform : PieceTransforms)
	{
		PieceCenter += PieceTransform.GetLocation();
	}
	if (!PieceTransforms.IsEmpty())
	{
		PieceCenter /= PieceTransforms.Num();
	}

	for (int32 PieceIndex = 0; PieceIndex < PieceTransforms.Num(); ++PieceIndex)
	{
		const FVector LocalOffset = PieceTransforms[PieceIndex].GetLocation() - PieceCenter;
		const FVector Offset = MeshTransform.TransformVector(LocalOffset);
		const FVector Outward = Offset.GetSafeNormal2D(UE_SMALL_NUMBER, FallbackOutward);
		FVector Velocity = Outward * BurstSpeed;
		if (bDirectionalHit)
		{
			Velocity += AttackDirection * PushSpeed + FVector::UpVector * LiftSpeed;
			const FVector SpinAxis = FVector::CrossProduct(FVector::UpVector, Outward);
			Collection->ApplyAngularVelocity(PieceIndex, SpinAxis * SpinSpeed);
		}
		Collection->ApplyLinearVelocity(PieceIndex, Velocity);
	}

	if (DissolveDuration > 0.0f)
	{
		const float DissolveStartTime = static_cast<float>(World.GetTimeSeconds()) + Lifetime;
		TerBreakableActorPrivate::SetDissolveParameters(*Collection, DissolveStartTime, DissolveDuration);
	}

	SpawnedDebris = Debris;
	Debris->SetLifeSpan(Lifetime + DissolveDuration);
}
