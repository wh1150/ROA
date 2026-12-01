#include "World/Breakable/TerBreakableActor.h"

#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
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

	FVector GetAttackDirection(const FGameplayEffectContextHandle& EffectContext)
	{
		const FTerGameplayEffectContext* Context = FTerGameplayEffectContext::Extract(EffectContext);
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
		const FGameplayEffectSpecHandle& Spec = Request.DamageSpec.IsValid()
			? Request.DamageSpec : Request.PoiseDamageSpec;
		const FGameplayEffectContextHandle EffectContext = Spec.IsValid()
			? Spec.Data->GetContext() : FGameplayEffectContextHandle();
		const FHitResult* HitResult = EffectContext.GetHitResult();
		const bool bSweptHit = HitResult && HitResult->TraceStart != HitResult->TraceEnd;

		FVector BreakLocation = MeshTransform.GetLocation();
		FVector PushDirection = TerBreakableActorPrivate::GetAttackDirection(EffectContext);
		if (bSweptHit)
		{
			BreakLocation = HitResult->bStartPenetrating ? HitResult->TraceStart : HitResult->ImpactPoint;
			const FVector SweepDirection = HitResult->TraceEnd - HitResult->TraceStart;
			PushDirection = SweepDirection.GetSafeNormal2D(UE_SMALL_NUMBER, PushDirection);
		}

		SpawnDebris(*World, MeshTransform, PushDirection, bSweptHit ? &BreakLocation : nullptr);

		if (World->GetNetMode() != NM_DedicatedServer)
		{
			if (BreakSound)
			{
				UGameplayStatics::PlaySoundAtLocation(World, BreakSound, BreakLocation);
			}
			if (BreakVFX)
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(
					World, BreakVFX, BreakLocation, MeshTransform.Rotator());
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

void ATerBreakableActor::SpawnDebris(
	UWorld& World, const FTransform& MeshTransform, const FVector& PushDirection, const FVector* SweepImpactPoint)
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

	const bool bDirectionalHit = !PushDirection.IsNearlyZero();
	const FVector FallbackOutward = MeshTransform.GetUnitAxis(EAxis::X).GetSafeNormal2D(
		UE_SMALL_NUMBER, FVector::ForwardVector);
	const TArray<FTransform> PieceTransforms = Collection->GetCurrentTransforms();

	FVector PieceCenter = FVector::ZeroVector;
	double MinDistance = 0.0;
	double DistanceRange = 0.0;
	if (SweepImpactPoint && !PieceTransforms.IsEmpty())
	{
		MinDistance = TNumericLimits<double>::Max();
		double MaxDistance = 0.0;
		for (const FTransform& PieceTransform : PieceTransforms)
		{
			const FVector PieceLocation = MeshTransform.TransformPosition(PieceTransform.GetLocation());
			const double Distance = FVector::Dist2D(*SweepImpactPoint, PieceLocation);
			MinDistance = FMath::Min(MinDistance, Distance);
			MaxDistance = FMath::Max(MaxDistance, Distance);
		}
		DistanceRange = MaxDistance - MinDistance;
	}
	else if (!PieceTransforms.IsEmpty())
	{
		for (const FTransform& PieceTransform : PieceTransforms)
		{
			PieceCenter += PieceTransform.GetLocation();
		}
		PieceCenter /= PieceTransforms.Num();
	}

	const bool bApplyFalloff = SweepImpactPoint && !FMath::IsNearlyZero(DistanceRange);
	for (int32 PieceIndex = 0; PieceIndex < PieceTransforms.Num(); ++PieceIndex)
	{
		const FVector PieceLocalLocation = PieceTransforms[PieceIndex].GetLocation();
		FVector Offset;
		double OutwardSpeed = BurstSpeed;
		if (SweepImpactPoint)
		{
			const FVector PieceLocation = MeshTransform.TransformPosition(PieceLocalLocation);
			Offset = PieceLocation - *SweepImpactPoint;
			if (bApplyFalloff)
			{
				const double Distance = FVector::Dist2D(*SweepImpactPoint, PieceLocation);
				const double Alpha = (Distance - MinDistance) / DistanceRange;
				OutwardSpeed *= FMath::Lerp(1.0, 1.0 - BurstFalloff, Alpha);
			}
		}
		else
		{
			Offset = MeshTransform.TransformVector(PieceLocalLocation - PieceCenter);
		}

		const FVector Outward = Offset.GetSafeNormal2D(UE_SMALL_NUMBER, FallbackOutward);
		FVector Velocity = Outward * OutwardSpeed;
		if (bDirectionalHit)
		{
			Velocity += PushDirection * PushSpeed + FVector::UpVector * LiftSpeed;
			const FVector SpinAxis = FVector::CrossProduct(FVector::UpVector, Outward);
			Collection->ApplyAngularVelocity(PieceIndex, SpinAxis * SpinSpeed);
		}
		Collection->ApplyLinearVelocity(PieceIndex, Velocity);
	}

	SpawnedDebris = Debris;

	const float Lifetime = DebrisLifetime;
	if (Lifetime > 0.0f)
	{
		const float DissolveDuration = FMath::Max(0.0f, DebrisDissolveDuration);
		if (DissolveDuration > 0.0f)
		{
			const float DissolveStartTime = static_cast<float>(World.GetTimeSeconds()) + Lifetime;
			TerBreakableActorPrivate::SetDissolveParameters(*Collection, DissolveStartTime, DissolveDuration);
		}

		Debris->SetLifeSpan(Lifetime + DissolveDuration);
	}
}
