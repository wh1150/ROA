// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "ScreenPass.h"

struct FPostProcessMaterialInputs;

struct FTerMeshBlendPassParams
{
	static constexpr int32 MaxVolumes = 16;

	FMatrix44f VolumeTranslatedWorldToLocal[MaxVolumes];
	FVector4f VolumeExtentAndFade[MaxVolumes];
	uint32 VolumeCount = 0;
	uint32 bIgnoreVolumes = 0;

	FIntRect ActiveScreenRect = FIntRect(0, 0, 0, 0);
	FVector4f BlendWidthsCm = FVector4f(6.0f, 14.0f, 24.0f, 36.0f);
	int32 SampleCount = 10;
	float MaxScreenRadiusPx = 28.0f;
	float NoiseStrength = 0.35f;
	float SlopeAttenuation = 0.75f;
	float DepthOcclusionScale = 0.002f;
	uint32 bTemporalDither = 1;
	uint32 DebugView = 0;
};

/**
 * Dispatches the MeshBlend Compute Shader pass over BeforeDOF SceneColor.
 */
TERPAINTSHADERS_API FScreenPassTexture AddTerMeshBlendPass(
	FRDGBuilder& GraphBuilder,
	const FSceneView& View,
	const FPostProcessMaterialInputs& Inputs,
	const FTerMeshBlendPassParams& Params);
