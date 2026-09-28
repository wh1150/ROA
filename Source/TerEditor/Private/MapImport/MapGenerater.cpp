// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapImport/MapGenerater.h"

#include "Components/SceneComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "Map/MapBuilding.h"
#include "MapImport/MapImageProcessor.h"

AMapGenerater::AMapGenerater()
{
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
}

void AMapGenerater::ProcessImage()
{
	ClearPreview();

	if (!MaskTexture)
	{
		LastResult = TEXT("Mask Texture is not set.");
		return;
	}

	FImage SourceImage;
	if (!MaskTexture->Source.GetMipImage(SourceImage, 0))
	{
		LastResult = TEXT("Could not read the texture source image.");
		return;
	}

	SourceImage.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	const int64 PixelCount = static_cast<int64>(SourceImage.SizeX) * SourceImage.SizeY;
	if (SourceImage.SizeX <= 0 || SourceImage.SizeY <= 0
		|| PixelCount > MAX_int32 || SourceImage.RawData.Num() != PixelCount * 4)
	{
		LastResult = TEXT("The texture source image has invalid dimensions.");
		return;
	}

	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(static_cast<int32>(PixelCount));
	for (int32 Index = 0; Index < Pixels.Num(); ++Index)
	{
		const int64 ByteIndex = static_cast<int64>(Index) * 4;
		Pixels[Index] = FColor(
			SourceImage.RawData[ByteIndex + 2],
			SourceImage.RawData[ByteIndex + 1],
			SourceImage.RawData[ByteIndex],
			SourceImage.RawData[ByteIndex + 3]);
	}

	FMapImageProcessOptions Options;
	Options.MinimumRegionArea = MinimumRegionArea;
	Options.SimplificationTolerance = SimplificationTolerance;

	FString Error;
	if (!FMapImageProcessor::ProcessPixels(
		Pixels,
		FIntPoint(SourceImage.SizeX, SourceImage.SizeY),
		Options,
		ProcessedResult,
		Error))
	{
		LastResult = Error;
		return;
	}

	for (const FMapImagePolygon& Polygon : ProcessedResult.Polygons)
	{
		if (Polygon.Type == EMapImageRegionType::Building)
		{
			++BuildingPolygonCount;
		}
		else
		{
			++RoadPolygonCount;
		}
		if (Polygon.bIsHole)
		{
			++HoleCount;
		}
	}

	CreatePreviewSplines();
	LastResult = FString::Printf(
		TEXT("Processed %d x %d texture: %d building polygons, %d road polygons, %d holes."),
		ProcessedResult.ImageSize.X,
		ProcessedResult.ImageSize.Y,
		BuildingPolygonCount,
		RoadPolygonCount,
		HoleCount);
}

void AMapGenerater::ClearPreview()
{
	for (USplineComponent* PreviewSpline : PreviewSplines)
	{
		if (IsValid(PreviewSpline))
		{
			PreviewSpline->DestroyComponent();
		}
	}

	PreviewSplines.Reset();
	ResetResult();
}

void AMapGenerater::GenerateBuildings()
{
	GeneratedBuildings.RemoveAll([](const AMapBuilding* Building)
	{
		return !IsValid(Building);
	});

	if (!GeneratedBuildings.IsEmpty())
	{
		LastResult = TEXT("Generated buildings already exist. Clear them before generating again.");
		return;
	}
	if (ProcessedResult.Polygons.IsEmpty())
	{
		LastResult = TEXT("Process an image before generating buildings.");
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		LastResult = TEXT("Could not access the editor world.");
		return;
	}

	const FVector2D ImageCenter(
		ProcessedResult.ImageSize.X * 0.5,
		ProcessedResult.ImageSize.Y * 0.5);
	int32 BuildingIndex = 0;
	for (const FMapImagePolygon& Polygon : ProcessedResult.Polygons)
	{
		if (Polygon.Type != EMapImageRegionType::Building || Polygon.bIsHole || Polygon.Points.Num() < 3)
		{
			continue;
		}

		FBox2D FootprintBounds(ForceInit);
		for (const FVector2D Point : Polygon.Points)
		{
			FootprintBounds += Point;
		}

		const FVector2D FootprintCenter = FootprintBounds.GetCenter();
		const FVector2D LocalCenter = (FootprintCenter - ImageCenter) * WorldUnitsPerPixel;
		FTransform BuildingTransform = GetActorTransform();
		BuildingTransform.SetLocation(GetActorTransform().TransformPosition(FVector(LocalCenter, 0.0)));

		FActorSpawnParameters SpawnParameters;
		SpawnParameters.Owner = this;
		SpawnParameters.ObjectFlags |= RF_Transactional;
		AMapBuilding* Building = World->SpawnActor<AMapBuilding>(
			AMapBuilding::StaticClass(),
			BuildingTransform,
			SpawnParameters);
		if (!Building)
		{
			continue;
		}

		TArray<FVector2D> LocalFootprint;
		LocalFootprint.Reserve(Polygon.Points.Num());
		for (const FVector2D Point : Polygon.Points)
		{
			LocalFootprint.Add((Point - FootprintCenter) * WorldUnitsPerPixel);
		}

		Building->SetFootprint(LocalFootprint, BuildingHeight);
		Building->SetActorLabel(FString::Printf(TEXT("MapBuilding_%03d"), ++BuildingIndex));
		GeneratedBuildings.Add(Building);
	}

	LastResult = FString::Printf(TEXT("Generated %d building actors."), GeneratedBuildings.Num());
}

void AMapGenerater::ClearGeneratedBuildings()
{
	for (AMapBuilding* Building : GeneratedBuildings)
	{
		if (IsValid(Building))
		{
			Building->Destroy();
		}
	}

	GeneratedBuildings.Reset();
	LastResult = TEXT("Generated buildings were cleared.");
}

void AMapGenerater::ResetResult()
{
	ProcessedResult = FMapImageProcessResult();
	BuildingPolygonCount = 0;
	RoadPolygonCount = 0;
	HoleCount = 0;
	LastResult.Reset();
}

void AMapGenerater::CreatePreviewSplines()
{
	const FVector2D ImageCenter(
		ProcessedResult.ImageSize.X * 0.5,
		ProcessedResult.ImageSize.Y * 0.5);

	for (int32 PolygonIndex = 0; PolygonIndex < ProcessedResult.Polygons.Num(); ++PolygonIndex)
	{
		const FMapImagePolygon& Polygon = ProcessedResult.Polygons[PolygonIndex];
		if (Polygon.Points.Num() < 3)
		{
			continue;
		}

		USplineComponent* PreviewSpline = NewObject<USplineComponent>(
			this,
			*FString::Printf(TEXT("MapPreviewSpline_%d"), PolygonIndex),
			RF_Transient | RF_Transactional);
		PreviewSpline->CreationMethod = EComponentCreationMethod::Instance;
		PreviewSpline->SetupAttachment(SceneRoot);
		AddInstanceComponent(PreviewSpline);
		PreviewSpline->RegisterComponent();

		TArray<FVector> SplinePoints;
		SplinePoints.Reserve(Polygon.Points.Num());
		for (const FVector2D Point : Polygon.Points)
		{
			const FVector2D CenteredPoint = (Point - ImageCenter) * WorldUnitsPerPixel;
			SplinePoints.Add(FVector(CenteredPoint.X, CenteredPoint.Y, PreviewHeight));
		}

		PreviewSpline->SetSplinePoints(SplinePoints, ESplineCoordinateSpace::Local, false);
		for (int32 PointIndex = 0; PointIndex < SplinePoints.Num(); ++PointIndex)
		{
			PreviewSpline->SetSplinePointType(PointIndex, ESplinePointType::Linear, false);
		}
		PreviewSpline->SetClosedLoop(true, true);
		PreviewSpline->SetDrawDebug(true);

		const FLinearColor PreviewColor = Polygon.Type == EMapImageRegionType::Building
			? FLinearColor::Red
			: FLinearColor::Green;
		PreviewSpline->SetUnselectedSplineSegmentColor(PreviewColor);
		PreviewSpline->SetSelectedSplineSegmentColor(PreviewColor);
		PreviewSplines.Add(PreviewSpline);
	}
}
