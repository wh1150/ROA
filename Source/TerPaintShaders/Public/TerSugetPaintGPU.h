#pragma once

#include "CoreMinimal.h"

class UTexture;
class UTexture2D;
class UTextureRenderTarget2D;

struct FTerSugetPaintGPUParameters
{
	FTerSugetPaintGPUParameters()
	{
		for (FVector4f& Point : SurfaceStart) Point = FVector4f(0, 0, 0, 0);
		for (FVector4f& Point : SurfaceEnd) Point = FVector4f(0, 0, 0, 0);
	}

	FVector3f CameraPosition, CameraForward, CameraRight, CameraUp;
	FVector4f SurfaceStart[8];
	FVector4f SurfaceEnd[8];
	FVector4f Color;
	float AspectRatio = 1;
	float TanHalfFOV = 1;
	float BrushRadius = 0;
	uint32 SegmentCount = 0;
	uint32 Erase = 0;
};

/** Enqueues one GPU texture update. Sources and destination must be different textures. */
TERPAINTSHADERS_API void DispatchSugetPaint(UTexture2D* PositionMap, UTexture* PreviousPaint,
	UTextureRenderTarget2D* VisibleDepth, UTextureRenderTarget2D* Output,
	const FTerSugetPaintGPUParameters& Parameters);
