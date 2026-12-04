#pragma once

#include "CoreMinimal.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "TerWetZonePhysicalMaterial.generated.h"

class UMaterialParameterCollection;
class UTexture2D;
class UWorld;
struct FHitResult;

/**
 * Landscape Wet_Area surface. SurfaceType is the dry surface; footsteps use PuddleSurfaceType only where the
 * Ultra Dynamic Weather puddle mask (DLWE_PuddleMask, as used by the landscape material) currently forms a puddle.
 */
UCLASS()
class TERGAME_API UTerWetZonePhysicalMaterial : public UPhysicalMaterial
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Wet Zone")
	TEnumAsByte<EPhysicalSurface> PuddleSurfaceType = SurfaceType_Default;

	/** UltraDynamicWeather_Parameters: Wet, DLWE_Puddle Coverage, DLWE Puddle Sharpness, DLWE Cutoff/Falloff, DLWE_Clouds Scale. */
	UPROPERTY(EditAnywhere, Category="Wet Zone")
	TObjectPtr<UMaterialParameterCollection> WeatherParameters;

	/** CPU-accessible copy of the puddle variation noise (DLWE_Noise_CPU). */
	UPROPERTY(EditAnywhere, Category="Wet Zone")
	TObjectPtr<UTexture2D> PuddleNoise;

	/** Puddle mask value (0-1) at or above which a step counts as a puddle. */
	UPROPERTY(EditAnywhere, Category="Wet Zone", meta=(ClampMin="0", ClampMax="1"))
	float PuddleThreshold = 0.5f;

	/** Dry SurfaceType, or PuddleSurfaceType when the weather currently forms a puddle at the hit. */
	EPhysicalSurface ResolveSurface(const UWorld& World, const FHitResult& Hit) const;
};
