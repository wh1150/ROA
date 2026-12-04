#include "Sound/TerWetZonePhysicalMaterial.h"

#include "Engine/HitResult.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "ImageCore.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeProxy.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace TerWetZonePrivate
{
	// UltraDynamicWeather_Parameters names read by DLWE_Puddles / DLWE_PuddleMask / DLWE_VariationClouds.
	const FName WetName(TEXT("Wet"));
	const FName PuddleCoverageName(TEXT("DLWE_Puddle Coverage"));
	const FName PuddleSharpnessName(TEXT("DLWE Puddle Sharpness"));
	const FName CutoffFalloffName(TEXT("DLWE Cutoff/Falloff"));
	const FName CloudsScaleName(TEXT("DLWE_Clouds Scale"));
	// M_M1_Landscape_FS_Weather scalar fed to the puddle function's Offset Coverage.
	const FName CoverageBoostName(TEXT("Wet Area Puddle Coverage Boost"));

	/** Bilinear, wrapping red-channel sample, matching the material's tiling texture sample. */
	float SampleNoise(const FImage& Image, const FVector2D& UV)
	{
		const double X = UV.X * Image.SizeX - 0.5;
		const double Y = UV.Y * Image.SizeY - 0.5;
		const double FloorX = FMath::FloorToDouble(X);
		const double FloorY = FMath::FloorToDouble(Y);
		const int64 X0 = static_cast<int64>(FloorX);
		const int64 Y0 = static_cast<int64>(FloorY);
		auto Texel = [&Image](int64 PX, int64 PY)
		{
			const int32 WX = static_cast<int32>(((PX % Image.SizeX) + Image.SizeX) % Image.SizeX);
			const int32 WY = static_cast<int32>(((PY % Image.SizeY) + Image.SizeY) % Image.SizeY);
			return Image.GetOnePixelLinear(WX, WY).R;
		};
		const float TX = static_cast<float>(X - FloorX);
		const float TY = static_cast<float>(Y - FloorY);
		return FMath::Lerp(
			FMath::Lerp(Texel(X0, Y0), Texel(X0 + 1, Y0), TX),
			FMath::Lerp(Texel(X0, Y0 + 1), Texel(X0 + 1, Y0 + 1), TX), TY);
	}

	float GetCoverageBoost(const FHitResult& Hit)
	{
		const ULandscapeHeightfieldCollisionComponent* Collision = Cast<ULandscapeHeightfieldCollisionComponent>(Hit.GetComponent());
		const ALandscapeProxy* Landscape = Collision ? Collision->GetLandscapeProxy() : nullptr;
		const UMaterialInterface* Material = Landscape ? Landscape->GetLandscapeMaterial() : nullptr;
		float Boost = 0.0f;
		if (Material) Material->GetScalarParameterValue(FHashedMaterialParameterInfo(CoverageBoostName), Boost);
		return Boost;
	}
}

EPhysicalSurface UTerWetZonePhysicalMaterial::ResolveSurface(const UWorld& World, const FHitResult& Hit) const
{
	using namespace TerWetZonePrivate;

	const EPhysicalSurface DrySurface = SurfaceType;
	const UMaterialParameterCollectionInstance* Weather = WeatherParameters ? World.GetParameterCollectionInstance(WeatherParameters) : nullptr;
	if (!Weather || !PuddleNoise) return DrySurface;

	float Wet = 0.0f;
	Weather->GetScalarParameterValue(WetName, Wet);
	if (Wet <= 0.0f) return DrySurface;

	float PuddleCoverage = 0.0f, Sharpness = 0.0f, CloudsScale = 0.0f;
	FLinearColor CutoffFalloff = FLinearColor::Black;
	Weather->GetScalarParameterValue(PuddleCoverageName, PuddleCoverage);
	Weather->GetScalarParameterValue(PuddleSharpnessName, Sharpness);
	Weather->GetScalarParameterValue(CloudsScaleName, CloudsScale);
	Weather->GetVectorParameterValue(CutoffFalloffName, CutoffFalloff);

	const FSharedImageConstRef Noise = PuddleNoise->GetCPUCopy();
	if (!Noise.IsValid() || Noise->SizeX <= 0 || Noise->SizeY <= 0 || FMath::IsNearlyZero(CloudsScale)) return DrySurface;

	// DLWE_PuddleMask with Material Wetness = Wet (Wet_Area weight 1), plus the landscape's slope-gated coverage boost.
	const float Slope = FMath::Clamp((static_cast<float>(Hit.ImpactNormal.Z) - CutoffFalloff.R) * CutoffFalloff.G, 0.0f, 1.0f);
	const float Boost = FMath::Clamp(GetCoverageBoost(Hit), 0.0f, 1.0f) * FMath::Clamp(Wet, 0.0f, 1.0f) * Slope;
	const float Coverage = Slope * PuddleCoverage * Wet + Boost;
	const FVector2D NoiseUV(Hit.ImpactPoint.X / CloudsScale, Hit.ImpactPoint.Y / CloudsScale);
	const float Puddle = FMath::Clamp((Coverage - SampleNoise(*Noise, NoiseUV)) * Sharpness, 0.0f, 1.0f);

	return Puddle >= PuddleThreshold ? PuddleSurfaceType.GetValue() : DrySurface;
}
