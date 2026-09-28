// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

enum class EMapImageRegionType : uint8
{
	Building,
	Road
};

struct FMapImagePolygon
{
	EMapImageRegionType Type = EMapImageRegionType::Building;
	// Pixel-boundary coordinates with the image Y axis flipped to point upward.
	TArray<FVector2D> Points;
	int32 PixelArea = 0;
	bool bIsHole = false;
};

struct FMapImageProcessOptions
{
	FColor BuildingColor = FColor::Red;
	FColor RoadColor = FColor::Green;
	FColor IgnoredColor = FColor::Blue;
	int32 MinimumRegionArea = 16;
	double SimplificationTolerance = 1.5;
};

struct FMapImageProcessResult
{
	FIntPoint ImageSize = FIntPoint::ZeroValue;
	TArray<FMapImagePolygon> Polygons;
};
