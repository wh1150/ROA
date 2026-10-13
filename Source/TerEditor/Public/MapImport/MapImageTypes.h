// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapImageTypes.generated.h"

UENUM()
enum class EMapImageRegionType : uint8
{
	Building,
	Road
};

USTRUCT()
struct FMapImagePolygon
{
	GENERATED_BODY()

	UPROPERTY()
	EMapImageRegionType Type = EMapImageRegionType::Building;
	// Pixel-boundary coordinates with the image Y axis flipped to point upward.
	UPROPERTY()
	TArray<FVector2D> Points;
	UPROPERTY()
	int32 PixelArea = 0;
	UPROPERTY()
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

USTRUCT()
struct FMapImageProcessResult
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint ImageSize = FIntPoint::ZeroValue;
	UPROPERTY()
	TArray<FMapImagePolygon> Polygons;
};
