// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapImport/MapGenerater.h"

#include "Algo/Reverse.h"
#include "Components/SceneComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "Map/MapBuilding.h"
#include "MapImport/MapImageProcessor.h"
#include "Elements/PCGDataFromActor.h"
#include "Elements/PCGSplineSampler.h"
#include "Elements/PCGSpawnActor.h"
#include "Elements/PCGStaticMeshSpawner.h"
#include "Elements/PCGTransformPoints.h"
#include "MeshSelectors/PCGMeshSelectorWeighted.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "ScopedTransaction.h"

namespace MapGenerator
{
	const FName BuildingSplineTag(TEXT("MapGenerator_Building"));
	const FName RoadBoundarySplineTag(TEXT("MapGenerator_RoadBoundary"));
}

AMapGenerater::AMapGenerater()
{
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SceneRoot->SetMobility(EComponentMobility::Static);
	SetRootComponent(SceneRoot);
	GenerationBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("GenerationBounds"));
	GenerationBounds->SetupAttachment(SceneRoot);
	GenerationBounds->SetMobility(EComponentMobility::Static);
	GenerationBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GenerationBounds->SetGenerateOverlapEvents(false);
	GenerationBounds->SetBoxExtent(FVector(50.0));
	PlacementComponent = CreateDefaultSubobject<UPCGComponent>(TEXT("SplinePlacement"));
	PlacementComponent->GenerationTrigger = EPCGComponentGenerationTrigger::GenerateOnDemand;
	SettlementComponent = CreateDefaultSubobject<UPCGComponent>(TEXT("SettlementPCG"));
	SettlementComponent->GenerationTrigger = EPCGComponentGenerationTrigger::GenerateOnDemand;
	const FString Base(TEXT("/Game/MapAssets/TheIronCapital/Models/"));
	for (int32 Index = 1; Index <= 6; ++Index)
	{
		SlumMeshes.Add(TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Base + FString::Printf(TEXT("SM_slum_%d.SM_slum_%d"), Index, Index))));
	}
	for (int32 Index = 1; Index <= 7; ++Index)
	{
		const FString Name = Index <= 3 ? FString::Printf(TEXT("SM_slum_detail_%d"), Index)
			: FString::Printf(TEXT("SM_slum_details_%d"), Index);
		DetailMeshes.Add(TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Base + Name + TEXT(".") + Name)));
	}
	for (int32 Index = 1; Index <= 3; ++Index)
	{
		RoadMeshes.Add(TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Base + FString::Printf(TEXT("SM_road_%d.SM_road_%d"), Index, Index))));
	}
}

void AMapGenerater::ProcessImage()
{
	if (!CanEditGeneratedMap())
	{
		return;
	}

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
	FMapImageProcessResult NewResult;
	if (!FMapImageProcessor::ProcessPixels(
		Pixels,
		FIntPoint(SourceImage.SizeX, SourceImage.SizeY),
		Options,
		NewResult,
		Error))
	{
		LastResult = Error;
		return;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("MapGenerator", "ProcessImage", "Process Map Image"));
	Modify();
	ClearPreview();
	ProcessedResult = MoveTemp(NewResult);
	SourceResult = ProcessedResult;
	AppliedWorldUnitsPerPixel = WorldUnitsPerPixel;
	AppliedPreviewHeight = PreviewHeight;
	GenerationBounds->Modify();
	GenerationBounds->SetBoxExtent(FVector(
		FMath::Max(1.0, ProcessedResult.ImageSize.X * WorldUnitsPerPixel * 0.5),
		FMath::Max(1.0, ProcessedResult.ImageSize.Y * WorldUnitsPerPixel * 0.5),
		FMath::Max(1.0, FMath::Abs(PreviewHeight))));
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
	if (!CanEditGeneratedMap())
	{
		return;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("MapGenerator", "ClearPreview", "Clear Map Splines"));
	Modify();
	ClearSplinePlacement();
	ClearSettlementPCG();
	for (USplineComponent* PreviewSpline : PreviewSplines)
	{
		if (IsValid(PreviewSpline))
		{
			PreviewSpline->Modify();
			RemoveInstanceComponent(PreviewSpline);
			PreviewSpline->DestroyComponent();
		}
	}

	PreviewSplines.Reset();
	ResetResult();
}

void AMapGenerater::GenerateBuildings()
{
	if (!CanEditGeneratedMap())
	{
		return;
	}
	if (!HasAppliedScale())
	{
		LastResult = TEXT("Apply Scale before generating buildings.");
		return;
	}
	GeneratedBuildings.RemoveAll([](const AMapBuilding* Building)
	{
		return !IsValid(Building);
	});

	if (!GeneratedBuildings.IsEmpty() && BuildingsByPolygon.IsEmpty())
	{
		LastResult = TEXT("Legacy generated buildings have no polygon links. Clear them before regenerating.");
		return;
	}
	if (ProcessedResult.Polygons.IsEmpty())
	{
		LastResult = TEXT("Process an image before generating buildings.");
		return;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("MapGenerator", "GenerateBuildings", "Update Map Buildings"));
	Modify();
	CapturePreviewEdits();
	if (SettlementGraph) { ClearSettlementPCG(); }
	UpdateBuildings();
	LastResult = FString::Printf(TEXT("Updated %d building actors from editable splines."), GeneratedBuildings.Num());
}

void AMapGenerater::UpdateBuildings()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		LastResult = TEXT("Could not access the editor world.");
		return;
	}

	const FVector2D ImageCenter(
		ProcessedResult.ImageSize.X * 0.5,
		ProcessedResult.ImageSize.Y * 0.5);
	for (auto It = BuildingsByPolygon.CreateIterator(); It; ++It)
	{
		const int32 PolygonIndex = It.Key();
		if (!ProcessedResult.Polygons.IsValidIndex(PolygonIndex)
			|| ProcessedResult.Polygons[PolygonIndex].Type != EMapImageRegionType::Building
			|| ProcessedResult.Polygons[PolygonIndex].bIsHole
			|| ProcessedResult.Polygons[PolygonIndex].Points.Num() < 3)
		{
			if (AMapBuilding* Building = It.Value(); IsValid(Building) && Building->GetOwner() == this)
			{
				Building->Modify();
				GeneratedBuildings.Remove(Building);
				World->DestroyActor(Building);
			}
			It.RemoveCurrent();
		}
	}
	int32 BuildingIndex = 0;
	for (int32 PolygonIndex = 0; PolygonIndex < ProcessedResult.Polygons.Num(); ++PolygonIndex)
	{
		const FMapImagePolygon& Polygon = ProcessedResult.Polygons[PolygonIndex];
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
		const FVector2D CenteredCenter = (FootprintCenter - ImageCenter) * WorldUnitsPerPixel;
		const FVector2D LocalCenter(-CenteredCenter.X, CenteredCenter.Y);
		FTransform BuildingTransform = GetActorTransform();
		BuildingTransform.SetLocation(GetActorTransform().TransformPosition(FVector(LocalCenter, 0.0)));

		AMapBuilding* Building = BuildingsByPolygon.FindRef(PolygonIndex);
		if (!IsValid(Building))
		{
			FActorSpawnParameters SpawnParameters;
			SpawnParameters.Owner = this;
			SpawnParameters.ObjectFlags |= RF_Transactional;
			Building = World->SpawnActor<AMapBuilding>(AMapBuilding::StaticClass(), BuildingTransform, SpawnParameters);
			if (Building)
			{
				GeneratedBuildings.Add(Building);
				BuildingsByPolygon.Add(PolygonIndex, Building);
			}
		}
		if (!Building)
		{
			continue;
		}
		if (Building->GetOwner() != this)
		{
			continue;
		}
		Building->Modify();
		Building->SetActorTransform(BuildingTransform);

		TArray<FVector2D> LocalFootprint;
		LocalFootprint.Reserve(Polygon.Points.Num());
		for (const FVector2D Point : Polygon.Points)
		{
			const FVector2D CenteredPoint = (Point - FootprintCenter) * WorldUnitsPerPixel;
			LocalFootprint.Add(FVector2D(-CenteredPoint.X, CenteredPoint.Y));
		}
		// Reflecting one axis reverses winding; keep the generated mesh facing outward.
		Algo::Reverse(LocalFootprint);

		Building->SetFootprint(LocalFootprint, BuildingHeight);
		Building->SetActorLabel(FString::Printf(TEXT("MapBuilding_%03d"), ++BuildingIndex));
	}

	GeneratedBuildings.RemoveAll([](const AMapBuilding* Building) { return !IsValid(Building); });
}

void AMapGenerater::ClearGeneratedBuildings()
{
	if (!CanEditGeneratedMap())
	{
		return;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("MapGenerator", "ClearBuildings", "Clear Map Buildings"));
	Modify();
	for (AMapBuilding* Building : GeneratedBuildings)
	{
		if (IsValid(Building) && Building->GetOwner() == this)
		{
			Building->Modify();
			GetWorld()->DestroyActor(Building);
		}
	}

	GeneratedBuildings.Reset();
	BuildingsByPolygon.Reset();
	LastResult = TEXT("Generated buildings were cleared.");
}

void AMapGenerater::ResetResult()
{
	ProcessedResult = FMapImageProcessResult();
	SourceResult = FMapImageProcessResult();
	BuildingPolygonCount = 0;
	RoadPolygonCount = 0;
	HoleCount = 0;
	LastResult.Reset();
}

void AMapGenerater::CreatePreviewSplines()
{
	PreviewSplines.SetNum(ProcessedResult.Polygons.Num());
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
			MakeUniqueObjectName(this, USplineComponent::StaticClass(), *FString::Printf(TEXT("MapPreviewSpline_%d"), PolygonIndex)),
			RF_Transactional);
		PreviewSpline->CreationMethod = EComponentCreationMethod::Instance;
		PreviewSpline->SetMobility(EComponentMobility::Static);
		PreviewSpline->SetupAttachment(SceneRoot);
		if (!Polygon.bIsHole)
		{
			PreviewSpline->ComponentTags.Add(Polygon.Type == EMapImageRegionType::Building
				? MapGenerator::BuildingSplineTag : MapGenerator::RoadBoundarySplineTag);
		}
		AddInstanceComponent(PreviewSpline);
		PreviewSpline->RegisterComponent();

		TArray<FVector> SplinePoints;
		SplinePoints.Reserve(Polygon.Points.Num());
		for (const FVector2D Point : Polygon.Points)
		{
			const FVector2D CenteredPoint = (Point - ImageCenter) * WorldUnitsPerPixel;
			// In the +Y-up top view, screen right is -X. Image processing already flips Y.
			SplinePoints.Add(FVector(-CenteredPoint.X, CenteredPoint.Y, PreviewHeight));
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
		PreviewSplines[PolygonIndex] = PreviewSpline;
	}
}

bool AMapGenerater::CanEditGeneratedMap()
{
	if (!GetWorld() || GetWorld()->IsGameWorld())
	{
		LastResult = TEXT("Map generation is only available in the editor world.");
		return false;
	}
	if (PlacementComponent->IsGenerating() || PlacementComponent->IsCleaningUp()
		|| SettlementComponent->IsGenerating() || SettlementComponent->IsCleaningUp())
	{
		LastResult = TEXT("Wait for the current PCG generation or cleanup to finish.");
		return false;
	}
	if (!GetActorScale3D().Equals(FVector::OneVector))
	{
		LastResult = TEXT("Keep the Generator actor scale at (1,1,1); use World Units Per Pixel for map scale.");
		return false;
	}
	if (!FMath::IsFinite(WorldUnitsPerPixel) || WorldUnitsPerPixel <= 0.0 || !FMath::IsFinite(PreviewHeight))
	{
		LastResult = TEXT("Map scale must be finite and positive; preview height must be finite.");
		return false;
	}
	return true;
}

bool AMapGenerater::HasAppliedScale() const
{
	return FMath::IsNearlyEqual(WorldUnitsPerPixel, AppliedWorldUnitsPerPixel)
		&& FMath::IsNearlyEqual(PreviewHeight, AppliedPreviewHeight);
}

void AMapGenerater::CapturePreviewEdits()
{
	const FVector2D ImageCenter(ProcessedResult.ImageSize.X * 0.5, ProcessedResult.ImageSize.Y * 0.5);
	for (int32 Index = 0; Index < PreviewSplines.Num(); ++Index)
	{
		const USplineComponent* Spline = PreviewSplines[Index];
		if (!IsValid(Spline) || !ProcessedResult.Polygons.IsValidIndex(Index))
		{
			continue;
		}
		TArray<FVector2D>& Points = ProcessedResult.Polygons[Index].Points;
		Points.Reset();
		for (int32 PointIndex = 0; PointIndex < Spline->GetNumberOfSplinePoints(); ++PointIndex)
		{
			const FVector Point = Spline->GetLocationAtSplinePoint(PointIndex, ESplineCoordinateSpace::World);
			const FVector LocalPoint = GetActorTransform().InverseTransformPosition(Point);
			Points.Add(FVector2D(-LocalPoint.X, LocalPoint.Y) / AppliedWorldUnitsPerPixel + ImageCenter);
		}
	}
}

void AMapGenerater::CalibrateScale()
{
	const double PixelDistance = FVector2D::Distance(CalibrationPixelA, CalibrationPixelB);
	if (!FMath::IsFinite(PixelDistance) || PixelDistance <= UE_DOUBLE_SMALL_NUMBER
		|| !FMath::IsFinite(CalibrationDistanceMeters) || CalibrationDistanceMeters <= 0.0)
	{
		LastResult = TEXT("Calibration requires two different pixel coordinates and a positive real distance.");
		return;
	}
	if (!CanEditGeneratedMap())
	{
		return;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("MapGenerator", "CalibrateScale", "Calibrate Map Scale"));
	Modify();
	WorldUnitsPerPixel = CalibrationDistanceMeters * 100.0 / PixelDistance;
	if (!PreviewSplines.IsEmpty())
	{
		ApplyScale();
	}
	else
	{
		LastResult = FString::Printf(TEXT("Calibrated %.3f cm/pixel. Process Image to generate the map."), WorldUnitsPerPixel);
	}
}

void AMapGenerater::ApplyScale()
{
	if (!CanEditGeneratedMap())
	{
		return;
	}
	if (PreviewSplines.IsEmpty() || AppliedWorldUnitsPerPixel <= 0.0)
	{
		LastResult = TEXT("Process an image before applying scale to the editable map.");
		return;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("MapGenerator", "ApplyScale", "Apply Map Scale"));
	Modify();
	CapturePreviewEdits();
	const double Ratio = WorldUnitsPerPixel / AppliedWorldUnitsPerPixel;
	const double HeightDelta = PreviewHeight - AppliedPreviewHeight;
	GenerationBounds->Modify();
	GenerationBounds->SetBoxExtent(FVector(
		GenerationBounds->GetUnscaledBoxExtent().X * Ratio,
		GenerationBounds->GetUnscaledBoxExtent().Y * Ratio,
		FMath::Max(1.0, FMath::Abs(PreviewHeight))));
	for (USplineComponent* Spline : PreviewSplines)
	{
		if (!IsValid(Spline))
		{
			continue;
		}
		Spline->Modify();
		TArray<FSplinePoint> Points;
		const FTransform SplineTransform = Spline->GetComponentTransform();
		const FTransform MapTransform = GetActorTransform();
		auto ScaleTangent = [&SplineTransform, &MapTransform, Ratio](const FVector& Tangent)
		{
			FVector MapTangent = MapTransform.InverseTransformVector(SplineTransform.TransformVector(Tangent));
			MapTangent.X *= Ratio;
			MapTangent.Y *= Ratio;
			return SplineTransform.InverseTransformVector(MapTransform.TransformVector(MapTangent));
		};
		for (int32 Index = 0; Index < Spline->GetNumberOfSplinePoints(); ++Index)
		{
			FSplinePoint Point = Spline->GetSplinePointAt(Index, ESplineCoordinateSpace::Local);
			FVector MapPoint = MapTransform.InverseTransformPosition(SplineTransform.TransformPosition(Point.Position));
			MapPoint.X *= Ratio;
			MapPoint.Y *= Ratio;
			MapPoint.Z += HeightDelta;
			Point.Position = SplineTransform.InverseTransformPosition(MapTransform.TransformPosition(MapPoint));
			Point.ArriveTangent = ScaleTangent(Point.ArriveTangent);
			Point.LeaveTangent = ScaleTangent(Point.LeaveTangent);
			Points.Add(Point);
		}
		Spline->ClearSplinePoints(false);
		Spline->AddPoints(Points, true);
	}
	AppliedWorldUnitsPerPixel = WorldUnitsPerPixel;
	AppliedPreviewHeight = PreviewHeight;
	if (!BuildingsByPolygon.IsEmpty())
	{
		UpdateBuildings();
	}
	const bool bHadPlacement = PlacementGraph != nullptr;
	if (bHadPlacement)
	{
		GenerateSplinePlacement();
	}
	if (SettlementGraph) { GenerateSettlementPCG(); }
	LastResult = FString::Printf(TEXT("Applied %.3f cm/pixel; building height and PCG spacing remain in real units."), WorldUnitsPerPixel);
}

void AMapGenerater::ClearSplinePlacement()
{
	if (!CanEditGeneratedMap())
	{
		return;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("MapGenerator", "ClearPlacement", "Clear Map Spline Placement"));
	Modify();
	PlacementComponent->Modify();
	PlacementComponent->CleanupLocalImmediate(true);
	PlacementComponent->SetGraph(nullptr);
	PlacementGraph = nullptr;
	LastResult = TEXT("Generated PCG spline placement was cleared.");
}

void AMapGenerater::GenerateSplinePlacement()
{
	if (!CanEditGeneratedMap())
	{
		return;
	}
	if (!HasAppliedScale())
	{
		LastResult = TEXT("Apply Scale before generating spline placement.");
		return;
	}
	if ((PlacementMesh != nullptr) == (PlacementActorClass != nullptr)
		|| !FMath::IsFinite(PlacementSpacingMeters) || PlacementSpacingMeters <= 0.0
		|| !FMath::IsFinite(PlacementStartOffsetMeters) || PlacementStartOffsetMeters < 0.0
		|| PlacementOffsetMeters.ContainsNaN() || PlacementRotationOffset.ContainsNaN())
	{
		LastResult = TEXT("Set exactly one mesh or actor class, a positive spacing and finite placement settings.");
		return;
	}
	if (PlacementActorClass && (PlacementActorClass->HasAnyClassFlags(CLASS_Abstract | CLASS_NotPlaceable)
		|| PlacementActorClass->IsChildOf(StaticClass())))
	{
		LastResult = TEXT("Choose a placeable actor class other than the Map Generator.");
		return;
	}
	const FName SplineTag = PlacementRegion == EMapImageRegionType::Building
		? MapGenerator::BuildingSplineTag : MapGenerator::RoadBoundarySplineTag;
	if (!PreviewSplines.ContainsByPredicate([SplineTag](const USplineComponent* Spline)
		{ return IsValid(Spline) && Spline->ComponentHasTag(SplineTag); }))
	{
		LastResult = TEXT("No editable splines match the selected placement region.");
		return;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("MapGenerator", "GeneratePlacement", "Generate Map Spline Placement"));
	Modify();
	CapturePreviewEdits();
	ClearSplinePlacement();
	PlacementGraph = NewObject<UPCGGraph>(this, NAME_None, RF_Transactional);

	UPCGDataFromActorSettings* InputSettings = nullptr;
	UPCGNode* InputNode = PlacementGraph->AddNodeOfType(InputSettings);
	InputSettings->ActorSelector.ActorFilter = EPCGActorFilter::Self;
	InputSettings->ComponentSelector.ComponentSelection = EPCGComponentSelection::ByTag;
	InputSettings->ComponentSelector.ComponentSelectionTag = SplineTag;
	InputSettings->bAlwaysRequeryActors = true;
	InputNode->UpdateAfterSettingsChangeDuringCreation();

	UPCGSplineSamplerSettings* SamplerSettings = nullptr;
	UPCGNode* SamplerNode = PlacementGraph->AddNodeOfType(SamplerSettings);
	SamplerSettings->SamplerParams.Mode = EPCGSplineSamplingMode::Distance;
	SamplerSettings->SamplerParams.DistanceIncrement = PlacementSpacingMeters * 100.0;
	SamplerSettings->SamplerParams.StartOffset = PlacementStartOffsetMeters * 100.0;
	// Exclude the repeated endpoint of a closed contour without changing the requested spacing.
	SamplerSettings->SamplerParams.EndOffset = 0.01f;
	SamplerSettings->SamplerParams.bUnbounded = true;
	SamplerSettings->SamplerParams.bFitToCurve = false;
	SamplerNode->UpdateAfterSettingsChangeDuringCreation();
	PlacementGraph->AddEdge(InputNode, PCGPinConstants::DefaultOutputLabel, SamplerNode, PCGSplineSamplerConstants::SplineLabel);

	UPCGTransformPointsSettings* TransformSettings = nullptr;
	UPCGNode* TransformNode = PlacementGraph->AddNodeOfType(TransformSettings);
	TransformSettings->OffsetMin = TransformSettings->OffsetMax = PlacementOffsetMeters * 100.0;
	TransformSettings->RotationMin = TransformSettings->RotationMax = PlacementRotationOffset;
	// Spline width metadata must not stretch the selected mesh or actor.
	TransformSettings->bAbsoluteScale = true;
	TransformSettings->ScaleMin = TransformSettings->ScaleMax = FVector::OneVector;
	PlacementGraph->AddEdge(SamplerNode, PCGPinConstants::DefaultOutputLabel, TransformNode, PCGPinConstants::DefaultInputLabel);

	UPCGNode* SpawnNode = nullptr;
	if (PlacementMesh)
	{
		UPCGStaticMeshSpawnerSettings* Settings = nullptr;
		SpawnNode = PlacementGraph->AddNodeOfType(Settings);
		Settings->SetMeshSelectorType(UPCGMeshSelectorWeighted::StaticClass());
		UPCGMeshSelectorWeighted* Selector = CastChecked<UPCGMeshSelectorWeighted>(Settings->MeshSelectorParameters);
		Selector->MeshEntries.Add(FPCGMeshSelectorWeightedEntry(PlacementMesh, 1));
	}
	else
	{
		UPCGSpawnActorSettings* Settings = nullptr;
		SpawnNode = PlacementGraph->AddNodeOfType(Settings);
		Settings->Option = EPCGSpawnActorOption::NoMerging;
		Settings->GenerationTrigger = EPCGSpawnActorGenerationTrigger::DoNotGenerate;
		Settings->SetTemplateActorClass(PlacementActorClass);
		Settings->AttachOptions = EPCGAttachOptions::Attached;
	}
	SpawnNode->UpdateAfterSettingsChangeDuringCreation();
	PlacementGraph->AddEdge(TransformNode, PCGPinConstants::DefaultOutputLabel, SpawnNode, PCGPinConstants::DefaultInputLabel);
	PlacementGraph->AddEdge(SpawnNode, PCGPinConstants::DefaultOutputLabel, PlacementGraph->GetOutputNode(), PCGPinConstants::DefaultOutputLabel);
	PlacementComponent->SetGraph(PlacementGraph);
	PlacementComponent->GenerateLocal(true);
	LastResult = FString::Printf(TEXT("PCG placement requested every %.2f m along %s splines."),
		PlacementSpacingMeters, PlacementRegion == EMapImageRegionType::Building ? TEXT("building boundary") : TEXT("road boundary"));
}
