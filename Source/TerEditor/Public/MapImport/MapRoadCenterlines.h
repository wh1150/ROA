// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "MapImport/MapRoadPCGSettings.h"

class TEREDITOR_API FMapRoadCenterlines
{
public:
	// Pixel coordinates use the original image (Y down). Returned paths use generator local space.
	static TArray<FMapRoadPath> Extract(TConstArrayView<FColor> Pixels, FIntPoint Size,
		double CmPerPixel, double MinimumLengthCm, double SurfaceHeightCm);
};
