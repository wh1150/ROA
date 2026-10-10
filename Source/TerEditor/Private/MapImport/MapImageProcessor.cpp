// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapImport/MapImageProcessor.h"

#include "Algo/Reverse.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"

namespace TerMapImage
{
	enum class EPixelClass : uint8
	{
		Building,
		Road,
		Ignored
	};

	struct FBoundaryEdge
	{
		FIntPoint Start;
		FIntPoint End;
		bool bVisited = false;
	};

	int32 ColorDistanceSquared(const FColor& A, const FColor& B)
	{
		const int32 RedDifference = static_cast<int32>(A.R) - static_cast<int32>(B.R);
		const int32 GreenDifference = static_cast<int32>(A.G) - static_cast<int32>(B.G);
		const int32 BlueDifference = static_cast<int32>(A.B) - static_cast<int32>(B.B);
		return RedDifference * RedDifference
			+ GreenDifference * GreenDifference
			+ BlueDifference * BlueDifference;
	}

	EPixelClass ClassifyPixel(const FColor& Pixel, const FMapImageProcessOptions& Options)
	{
		if (Pixel.A == 0)
		{
			return EPixelClass::Ignored;
		}

		const int32 BuildingDistance = ColorDistanceSquared(Pixel, Options.BuildingColor);
		const int32 RoadDistance = ColorDistanceSquared(Pixel, Options.RoadColor);
		const int32 IgnoredDistance = ColorDistanceSquared(Pixel, Options.IgnoredColor);

		if (IgnoredDistance <= BuildingDistance && IgnoredDistance <= RoadDistance)
		{
			return EPixelClass::Ignored;
		}
		if (BuildingDistance <= RoadDistance)
		{
			return EPixelClass::Building;
		}
		return EPixelClass::Road;
	}

	bool IsInside(const FIntPoint Point, const FIntPoint ImageSize)
	{
		return Point.X >= 0 && Point.Y >= 0 && Point.X < ImageSize.X && Point.Y < ImageSize.Y;
	}

	int32 ToIndex(const FIntPoint Point, const FIntPoint ImageSize)
	{
		return Point.Y * ImageSize.X + Point.X;
	}

	double PointToSegmentDistanceSquared(const FVector2D& Point, const FVector2D& Start, const FVector2D& End)
	{
		const FVector2D Segment = End - Start;
		const double SegmentLengthSquared = Segment.SizeSquared();
		if (SegmentLengthSquared <= UE_DOUBLE_SMALL_NUMBER)
		{
			return FVector2D::DistSquared(Point, Start);
		}

		const double Alpha = FMath::Clamp(FVector2D::DotProduct(Point - Start, Segment) / SegmentLengthSquared, 0.0, 1.0);
		return FVector2D::DistSquared(Point, Start + Segment * Alpha);
	}

	void SimplifyPolylineRecursive(
		const TArray<FVector2D>& Points,
		const int32 StartIndex,
		const int32 EndIndex,
		const double ToleranceSquared,
		TBitArray<>& KeptPoints)
	{
		double MaximumDistanceSquared = 0.0;
		int32 FurthestIndex = INDEX_NONE;
		for (int32 Index = StartIndex + 1; Index < EndIndex; ++Index)
		{
			const double DistanceSquared = PointToSegmentDistanceSquared(Points[Index], Points[StartIndex], Points[EndIndex]);
			if (DistanceSquared > MaximumDistanceSquared)
			{
				MaximumDistanceSquared = DistanceSquared;
				FurthestIndex = Index;
			}
		}

		if (FurthestIndex != INDEX_NONE && MaximumDistanceSquared > ToleranceSquared)
		{
			KeptPoints[FurthestIndex] = true;
			SimplifyPolylineRecursive(Points, StartIndex, FurthestIndex, ToleranceSquared, KeptPoints);
			SimplifyPolylineRecursive(Points, FurthestIndex, EndIndex, ToleranceSquared, KeptPoints);
		}
	}

	TArray<FVector2D> SimplifyOpenPolyline(const TArray<FVector2D>& Points, const double Tolerance)
	{
		if (Points.Num() <= 2)
		{
			return Points;
		}

		TBitArray<> KeptPoints(false, Points.Num());
		KeptPoints[0] = true;
		KeptPoints[Points.Num() - 1] = true;
		SimplifyPolylineRecursive(Points, 0, Points.Num() - 1, Tolerance * Tolerance, KeptPoints);

		TArray<FVector2D> SimplifiedPoints;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			if (KeptPoints[Index])
			{
				SimplifiedPoints.Add(Points[Index]);
			}
		}
		return SimplifiedPoints;
	}

	void SimplifyClosedPolygon(TArray<FVector2D>& Points, const double Tolerance)
	{
		if (Points.Num() <= 3 || Tolerance <= 0.0)
		{
			return;
		}

		int32 OppositeIndex = 1;
		double MaximumDistanceSquared = 0.0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const double DistanceSquared = FVector2D::DistSquared(Points[0], Points[Index]);
			if (DistanceSquared > MaximumDistanceSquared)
			{
				MaximumDistanceSquared = DistanceSquared;
				OppositeIndex = Index;
			}
		}

		TArray<FVector2D> FirstHalf;
		for (int32 Index = 0; Index <= OppositeIndex; ++Index)
		{
			FirstHalf.Add(Points[Index]);
		}

		TArray<FVector2D> SecondHalf;
		for (int32 Index = OppositeIndex; Index < Points.Num(); ++Index)
		{
			SecondHalf.Add(Points[Index]);
		}
		SecondHalf.Add(Points[0]);

		FirstHalf = SimplifyOpenPolyline(FirstHalf, Tolerance);
		SecondHalf = SimplifyOpenPolyline(SecondHalf, Tolerance);

		TArray<FVector2D> SimplifiedPoints = MoveTemp(FirstHalf);
		for (int32 Index = 1; Index + 1 < SecondHalf.Num(); ++Index)
		{
			SimplifiedPoints.Add(SecondHalf[Index]);
		}
		if (SimplifiedPoints.Num() >= 3)
		{
			Points = MoveTemp(SimplifiedPoints);
		}
	}

	double SignedArea(const TArray<FVector2D>& Points)
	{
		double Area = 0.0;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FVector2D& Current = Points[Index];
			const FVector2D& Next = Points[(Index + 1) % Points.Num()];
			Area += Current.X * Next.Y - Next.X * Current.Y;
		}
		return Area * 0.5;
	}

	TArray<FBoundaryEdge> BuildBoundaryEdges(
		const TArray<FIntPoint>& RegionPixels,
		const TBitArray<>& RegionMask,
		const FIntPoint ImageSize)
	{
		TArray<FBoundaryEdge> Edges;
		Edges.Reserve(RegionPixels.Num() * 2);

		auto IsRegionPixel = [&RegionMask, ImageSize](const FIntPoint Point)
		{
			return IsInside(Point, ImageSize) && RegionMask[ToIndex(Point, ImageSize)];
		};

		for (const FIntPoint Pixel : RegionPixels)
		{
			if (!IsRegionPixel(Pixel + FIntPoint(0, -1)))
			{
				Edges.Add({Pixel, Pixel + FIntPoint(1, 0)});
			}
			if (!IsRegionPixel(Pixel + FIntPoint(1, 0)))
			{
				Edges.Add({Pixel + FIntPoint(1, 0), Pixel + FIntPoint(1, 1)});
			}
			if (!IsRegionPixel(Pixel + FIntPoint(0, 1)))
			{
				Edges.Add({Pixel + FIntPoint(1, 1), Pixel + FIntPoint(0, 1)});
			}
			if (!IsRegionPixel(Pixel + FIntPoint(-1, 0)))
			{
				Edges.Add({Pixel + FIntPoint(0, 1), Pixel});
			}
		}

		return Edges;
	}

	TArray<TArray<FVector2D>> TraceBoundaryLoops(TArray<FBoundaryEdge>& Edges, const int32 ImageHeight)
	{
		TArray<TArray<FVector2D>> Loops;
		TMap<FIntPoint, TArray<int32>> EdgesByStart;
		for (int32 EdgeIndex = 0; EdgeIndex < Edges.Num(); ++EdgeIndex)
		{
			EdgesByStart.FindOrAdd(Edges[EdgeIndex].Start).Add(EdgeIndex);
		}

		for (int32 EdgeIndex = 0; EdgeIndex < Edges.Num(); ++EdgeIndex)
		{
			if (Edges[EdgeIndex].bVisited)
			{
				continue;
			}

			const FIntPoint LoopStart = Edges[EdgeIndex].Start;
			FBoundaryEdge& FirstEdge = Edges[EdgeIndex];
			FirstEdge.bVisited = true;
			FIntPoint Current = FirstEdge.End;
			FIntPoint IncomingDirection = Edges[EdgeIndex].End - Edges[EdgeIndex].Start;
			TArray<FVector2D> Loop;
			Loop.Add(FVector2D(FirstEdge.Start.X, ImageHeight - FirstEdge.Start.Y));

			while (Current != LoopStart)
			{
				int32 NextEdgeIndex = INDEX_NONE;
				int32 BestTurnPriority = MAX_int32;
				const TArray<int32>* CandidateIndices = EdgesByStart.Find(Current);
				if (CandidateIndices)
				{
					const FIntPoint RightDirection(-IncomingDirection.Y, IncomingDirection.X);
					const FIntPoint LeftDirection(IncomingDirection.Y, -IncomingDirection.X);
					for (const int32 CandidateIndex : *CandidateIndices)
					{
						if (Edges[CandidateIndex].bVisited)
						{
							continue;
						}

						const FIntPoint CandidateDirection = Edges[CandidateIndex].End - Edges[CandidateIndex].Start;
						const int32 TurnPriority = CandidateDirection == RightDirection ? 0
							: CandidateDirection == IncomingDirection ? 1
							: CandidateDirection == LeftDirection ? 2
							: 3;
						if (TurnPriority < BestTurnPriority)
						{
							BestTurnPriority = TurnPriority;
							NextEdgeIndex = CandidateIndex;
						}
					}
				}

				if (NextEdgeIndex == INDEX_NONE)
				{
					Loop.Reset();
					break;
				}

				FBoundaryEdge& Edge = Edges[NextEdgeIndex];
				Edge.bVisited = true;
				Loop.Add(FVector2D(Edge.Start.X, ImageHeight - Edge.Start.Y));
				IncomingDirection = Edge.End - Edge.Start;
				Current = Edge.End;
			}

			if (Loop.Num() >= 3)
			{
				Loops.Add(MoveTemp(Loop));
			}
		}

		return Loops;
	}

	void ExtractRegions(
		const TArray<EPixelClass>& PixelClasses,
		const EPixelClass TargetClass,
		const EMapImageRegionType RegionType,
		const FIntPoint ImageSize,
		const FMapImageProcessOptions& Options,
		TArray<FMapImagePolygon>& OutPolygons)
	{
		TBitArray<> Visited(false, PixelClasses.Num());
		const FIntPoint Neighbors[] = {
			FIntPoint(1, 0),
			FIntPoint(-1, 0),
			FIntPoint(0, 1),
			FIntPoint(0, -1)
		};

		for (int32 StartIndex = 0; StartIndex < PixelClasses.Num(); ++StartIndex)
		{
			if (Visited[StartIndex] || PixelClasses[StartIndex] != TargetClass)
			{
				continue;
			}

			TArray<FIntPoint> RegionPixels;
			TArray<FIntPoint> PendingPixels;
			const FIntPoint Start(StartIndex % ImageSize.X, StartIndex / ImageSize.X);
			PendingPixels.Add(Start);
			Visited[StartIndex] = true;

			while (!PendingPixels.IsEmpty())
			{
				const FIntPoint Pixel = PendingPixels.Pop(EAllowShrinking::No);
				RegionPixels.Add(Pixel);

				for (const FIntPoint NeighborOffset : Neighbors)
				{
					const FIntPoint Neighbor = Pixel + NeighborOffset;
					if (!IsInside(Neighbor, ImageSize))
					{
						continue;
					}

					const int32 NeighborIndex = ToIndex(Neighbor, ImageSize);
					if (!Visited[NeighborIndex] && PixelClasses[NeighborIndex] == TargetClass)
					{
						Visited[NeighborIndex] = true;
						PendingPixels.Add(Neighbor);
					}
				}
			}

			if (RegionPixels.Num() < Options.MinimumRegionArea)
			{
				continue;
			}

			TBitArray<> RegionMask(false, PixelClasses.Num());
			for (const FIntPoint Pixel : RegionPixels)
			{
				RegionMask[ToIndex(Pixel, ImageSize)] = true;
			}

			TArray<FBoundaryEdge> BoundaryEdges = BuildBoundaryEdges(RegionPixels, RegionMask, ImageSize);
			TArray<TArray<FVector2D>> BoundaryLoops = TraceBoundaryLoops(BoundaryEdges, ImageSize.Y);
			for (TArray<FVector2D>& BoundaryLoop : BoundaryLoops)
			{
				SimplifyClosedPolygon(BoundaryLoop, Options.SimplificationTolerance);
				const bool bIsHole = SignedArea(BoundaryLoop) > 0.0;
				Algo::Reverse(BoundaryLoop);
				FMapImagePolygon& Polygon = OutPolygons.AddDefaulted_GetRef();
				Polygon.Type = RegionType;
				Polygon.PixelArea = RegionPixels.Num();
				Polygon.bIsHole = bIsHole;
				Polygon.Points = MoveTemp(BoundaryLoop);
			}
		}
	}
}

bool FMapImageProcessor::ProcessPng(
	const FString& FilePath,
	const FMapImageProcessOptions& Options,
	FMapImageProcessResult& OutResult,
	FString& OutError)
{
	OutResult = FMapImageProcessResult();
	OutError.Reset();

	TArray64<uint8> CompressedData;
	if (!FFileHelper::LoadFileToArray(CompressedData, *FilePath))
	{
		OutError = FString::Printf(TEXT("Could not read PNG file: %s"), *FilePath);
		return false;
	}

	IImageWrapperModule& ImageWrapperModule =
		FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const TSharedPtr<IImageWrapper> PngWrapper = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
	if (!PngWrapper.IsValid() || !PngWrapper->SetCompressed(CompressedData.GetData(), CompressedData.Num()))
	{
		OutError = TEXT("The file is not a valid PNG image.");
		return false;
	}

	TArray64<uint8> RawData;
	if (!PngWrapper->GetRaw(ERGBFormat::BGRA, 8, RawData))
	{
		OutError = TEXT("Could not decode PNG pixels.");
		return false;
	}

	const int64 DecodedWidth = PngWrapper->GetWidth();
	const int64 DecodedHeight = PngWrapper->GetHeight();
	if (DecodedWidth <= 0 || DecodedHeight <= 0
		|| DecodedWidth > MAX_int32 || DecodedHeight > MAX_int32
		|| DecodedWidth * DecodedHeight > MAX_int32
		|| RawData.Num() != DecodedWidth * DecodedHeight * 4)
	{
		OutError = TEXT("The decoded PNG has invalid dimensions.");
		return false;
	}
	const int32 Width = static_cast<int32>(DecodedWidth);
	const int32 Height = static_cast<int32>(DecodedHeight);

	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(Width * Height);
	for (int32 Index = 0; Index < Pixels.Num(); ++Index)
	{
		const int64 ByteIndex = static_cast<int64>(Index) * 4;
		Pixels[Index] = FColor(
			RawData[ByteIndex + 2],
			RawData[ByteIndex + 1],
			RawData[ByteIndex],
			RawData[ByteIndex + 3]);
	}

	return ProcessPixels(Pixels, FIntPoint(Width, Height), Options, OutResult, OutError);
}

bool FMapImageProcessor::ProcessPixels(
	const TConstArrayView<FColor> Pixels,
	const FIntPoint ImageSize,
	const FMapImageProcessOptions& Options,
	FMapImageProcessResult& OutResult,
	FString& OutError)
{
	OutResult = FMapImageProcessResult();
	OutError.Reset();

	if (ImageSize.X <= 0 || ImageSize.Y <= 0)
	{
		OutError = TEXT("Image dimensions must be positive.");
		return false;
	}
	const int64 ExpectedPixelCount = static_cast<int64>(ImageSize.X) * ImageSize.Y;
	if (ExpectedPixelCount > MAX_int32 || Pixels.Num() != ExpectedPixelCount)
	{
		OutError = TEXT("Pixel count does not match the image dimensions.");
		return false;
	}
	if (Options.MinimumRegionArea < 1)
	{
		OutError = TEXT("Minimum region area must be at least one pixel.");
		return false;
	}

	TArray<TerMapImage::EPixelClass> PixelClasses;
	PixelClasses.Reserve(Pixels.Num());
	for (const FColor& Pixel : Pixels)
	{
		PixelClasses.Add(TerMapImage::ClassifyPixel(Pixel, Options));
	}

	OutResult.ImageSize = ImageSize;
	TerMapImage::ExtractRegions(
		PixelClasses,
		TerMapImage::EPixelClass::Building,
		EMapImageRegionType::Building,
		ImageSize,
		Options,
		OutResult.Polygons);
	TerMapImage::ExtractRegions(
		PixelClasses,
		TerMapImage::EPixelClass::Road,
		EMapImageRegionType::Road,
		ImageSize,
		Options,
		OutResult.Polygons);
	return true;
}
