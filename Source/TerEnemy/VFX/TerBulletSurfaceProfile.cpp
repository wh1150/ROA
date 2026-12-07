#include "VFX/TerBulletSurfaceProfile.h"

#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

const FTerBulletSurfaceEffect& UTerBulletSurfaceProfile::FindEffect(const UPhysicalMaterial* Material) const
{
	if (Material)
	{
		for (const FTerBulletSurfaceEntry& Entry : Surfaces)
		{
			if (Entry.PhysicalMaterial && Entry.PhysicalMaterial->SurfaceType == Material->SurfaceType)
			{
				return Entry.Effect;
			}
		}
	}
	return DefaultEffect;
}

void UTerBulletSurfaceProfile::PlayImpact(UObject* WorldContextObject, const FHitResult& Hit) const
{
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	UPrimitiveComponent* Surface = Hit.GetComponent();
	if (!World || World->GetNetMode() == NM_DedicatedServer || !Hit.bBlockingHit ||
		!IsValid(Surface) || Cast<APawn>(Hit.GetActor())) return;

	const FTerBulletSurfaceEffect& Effect = FindEffect(Hit.PhysMaterial.Get());
	const FVector Normal = Hit.ImpactNormal.GetSafeNormal();
	if (Normal.IsNearlyZero()) return;
	const FVector Location = Hit.ImpactPoint + Normal * 0.5f;
	if (Effect.System)
	{
		const FTransform Transform = Effect.EffectOffset * FTransform(FRotationMatrix::MakeFromZ(Normal).ToQuat(), Location);
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Effect.System, Transform.GetLocation(),
			Transform.Rotator(), Transform.GetScale3D(), true, true, ENCPoolMethod::AutoRelease);
	}
	if (!Surface->bReceivesDecals || Effect.DecalMaterials.IsEmpty()) return;
	UMaterialInterface* Material = Effect.DecalMaterials[FMath::RandHelper(Effect.DecalMaterials.Num())];
	if (!Material) return;
	FRotator Rotation = (-Normal).Rotation();
	Rotation.Roll = FMath::FRandRange(0.f, 360.f);
	// Attach to moving environment surfaces without affecting character hit decals.
	if (UDecalComponent* Decal = UGameplayStatics::SpawnDecalAttached(Material, Effect.DecalSize,
		Surface, Hit.BoneName, Location, Rotation, EAttachLocation::KeepWorldPosition, 0.f))
	{
		Decal->SetFadeOut(FMath::Max(0.f, Effect.DecalHoldTime), FMath::Max(0.01f, Effect.DecalFadeTime), false);
	}
}
