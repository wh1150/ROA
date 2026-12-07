#pragma once

#include "Engine/DataAsset.h"
#include "Engine/HitResult.h"
#include "TerBulletSurfaceProfile.generated.h"

class UNiagaraSystem;
class UMaterialInterface;
class UPhysicalMaterial;

USTRUCT(BlueprintType)
struct FTerBulletSurfaceEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Impact")
	TObjectPtr<UNiagaraSystem> System;

	/** GunFX impacts emit along local +Z, aligned to the surface normal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Impact")
	FTransform EffectOffset = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Decal")
	TArray<TObjectPtr<UMaterialInterface>> DecalMaterials;

	/** X is projection depth, Y/Z are the surface dimensions, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Decal", meta=(ClampMin="0.1"))
	FVector DecalSize = FVector(4.f, 10.f, 10.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Decal", meta=(ClampMin="0.0"))
	float DecalHoldTime = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Decal", meta=(ClampMin="0.01"))
	float DecalFadeTime = 1.f;
};

USTRUCT(BlueprintType)
struct FTerBulletSurfaceEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface")
	FName SurfaceName;

	/** Matches Surface Type, as in the melee surface profile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface")
	TObjectPtr<UPhysicalMaterial> PhysicalMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface")
	FTerBulletSurfaceEffect Effect;
};

/** Environment bullet impacts only; character hit reactions remain separate. */
UCLASS(BlueprintType)
class TERENEMY_API UTerBulletSurfaceProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surface Hits", meta=(TitleProperty="SurfaceName"))
	TArray<FTerBulletSurfaceEntry> Surfaces;

	/** Used for unassigned or unmapped physical materials. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surface Hits")
	FTerBulletSurfaceEffect DefaultEffect;

	const FTerBulletSurfaceEffect& FindEffect(const UPhysicalMaterial* Material) const;

	UFUNCTION(BlueprintCallable, Category="Surface Hits", meta=(WorldContext="WorldContextObject"))
	void PlayImpact(UObject* WorldContextObject, const FHitResult& Hit) const;
};
