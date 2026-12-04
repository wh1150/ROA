// Copyright Epic Games, Inc. All Rights Reserved.

#include "Rendering/TerMeshBlendColoring.h"

namespace TerMeshBlendColoringPrivate
{
	struct FIntCellKey
	{
		int32 X = 0;
		int32 Y = 0;
		int32 Z = 0;

		bool operator==(const FIntCellKey& Other) const
		{
			return X == Other.X && Y == Other.Y && Z == Other.Z;
		}
	};

	uint32 GetTypeHash(const FIntCellKey& Key)
	{
		return HashCombine(HashCombine(::GetTypeHash(Key.X), ::GetTypeHash(Key.Y)), ::GetTypeHash(Key.Z));
	}
}

namespace TerMeshBlend
{
	FTerMeshBlendColoringResult AssignMeshBlendIds(
		TConstArrayView<FTerMeshBlendColoringNode> Nodes,
		int32 MinColorId,
		int32 MaxColorId,
		float CellSizeCm)
	{
		using namespace TerMeshBlendColoringPrivate;

		FTerMeshBlendColoringResult Result;
		const int32 N = Nodes.Num();
		if (N == 0)
		{
			return Result;
		}

		if (MinColorId > MaxColorId)
		{
			Swap(MinColorId, MaxColorId);
		}
		const int32 ColorCount = MaxColorId - MinColorId + 1;
		Result.AssignedColors.Init(0, N);

		const float SafeCellSize = FMath::Max(CellSizeCm, 10.0f);
		constexpr int32 MaxCellsPerAxis = 8;

		TArray<FBox> PaddedBoxes;
		PaddedBoxes.SetNumUninitialized(N);
		TMap<FIntCellKey, TArray<int32>> Grid;
		TArray<int32> OversizedNodes;

		for (int32 i = 0; i < N; ++i)
		{
			const FTerMeshBlendColoringNode& Node = Nodes[i];
			const FBox Box = Node.WorldBounds.IsValid
				? Node.WorldBounds.ExpandBy(FMath::Max(0.0f, Node.PaddingCm))
				: FBox(FVector::ZeroVector, FVector::ZeroVector);
			PaddedBoxes[i] = Box;

			const int32 MinX = FMath::FloorToInt(Box.Min.X / SafeCellSize);
			const int32 MinY = FMath::FloorToInt(Box.Min.Y / SafeCellSize);
			const int32 MinZ = FMath::FloorToInt(Box.Min.Z / SafeCellSize);
			const int32 MaxX = FMath::FloorToInt(Box.Max.X / SafeCellSize);
			const int32 MaxY = FMath::FloorToInt(Box.Max.Y / SafeCellSize);
			const int32 MaxZ = FMath::FloorToInt(Box.Max.Z / SafeCellSize);

			if ((MaxX - MinX + 1) > MaxCellsPerAxis
				|| (MaxY - MinY + 1) > MaxCellsPerAxis
				|| (MaxZ - MinZ + 1) > MaxCellsPerAxis)
			{
				OversizedNodes.Add(i);
				continue;
			}

			for (int32 Z = MinZ; Z <= MaxZ; ++Z)
			{
				for (int32 Y = MinY; Y <= MaxY; ++Y)
				{
					for (int32 X = MinX; X <= MaxX; ++X)
					{
						Grid.FindOrAdd({ X, Y, Z }).Add(i);
					}
				}
			}
		}

		// Build symmetric adjacency list.
		TArray<TArray<int32>> Adj;
		Adj.SetNum(N);

		auto TryAddEdge = [&](int32 A, int32 B)
		{
			if (A == B)
			{
				return;
			}
			if (Nodes[A].bIsFixed && Nodes[B].bIsFixed)
			{
				return;
			}
			if (PaddedBoxes[A].Intersect(PaddedBoxes[B]))
			{
				Adj[A].AddUnique(B);
				Adj[B].AddUnique(A);
			}
		};

		for (const auto& CellPair : Grid)
		{
			const TArray<int32>& Bucket = CellPair.Value;
			for (int32 a = 0; a < Bucket.Num(); ++a)
			{
				for (int32 b = a + 1; b < Bucket.Num(); ++b)
				{
					TryAddEdge(Bucket[a], Bucket[b]);
				}
			}
		}

		for (int32 LargeIdx : OversizedNodes)
		{
			for (int32 Other = 0; Other < N; ++Other)
			{
				TryAddEdge(LargeIdx, Other);
			}
		}

		// Pre-assign fixed nodes and track neighbor color counts for DSATUR.
		TArray<bool> bColored;
		bColored.Init(false, N);
		TArray<TSet<int32>> NeighborPalette;
		NeighborPalette.SetNum(N);

		int32 RemainingUncolored = 0;
		for (int32 i = 0; i < N; ++i)
		{
			if (Nodes[i].bIsFixed)
			{
				Result.AssignedColors[i] = Nodes[i].FixedColor;
				bColored[i] = true;
				if (Nodes[i].FixedColor >= MinColorId && Nodes[i].FixedColor <= MaxColorId)
				{
					Result.MaxColorUsed = FMath::Max(Result.MaxColorUsed, Nodes[i].FixedColor);
				}
				for (int32 Neighbor : Adj[i])
				{
					NeighborPalette[Neighbor].Add(Nodes[i].FixedColor);
				}
			}
			else
			{
				++RemainingUncolored;
			}
		}

		TArray<int32> ConflictCounts;
		ConflictCounts.SetNumZeroed(ColorCount);

		while (RemainingUncolored > 0)
		{
			int32 BestNode = INDEX_NONE;
			int32 BestSaturation = -1;
			int32 BestDegree = -1;

			for (int32 i = 0; i < N; ++i)
			{
				if (bColored[i])
				{
					continue;
				}
				const int32 Sat = NeighborPalette[i].Num();
				const int32 Deg = Adj[i].Num();
				if (Sat > BestSaturation || (Sat == BestSaturation && Deg > BestDegree))
				{
					BestNode = i;
					BestSaturation = Sat;
					BestDegree = Deg;
				}
			}

			check(BestNode != INDEX_NONE);

			// Count neighbor color collisions across [MinColorId, MaxColorId].
			FMemory::Memzero(ConflictCounts.GetData(), ConflictCounts.Num() * sizeof(int32));
			for (int32 Neighbor : Adj[BestNode])
			{
				if (!bColored[Neighbor])
				{
					continue;
				}
				const int32 C = Result.AssignedColors[Neighbor];
				if (C >= MinColorId && C <= MaxColorId)
				{
					++ConflictCounts[C - MinColorId];
				}
			}

			int32 ChosenColor = MinColorId;
			int32 MinConflicts = TNumericLimits<int32>::Max();
			for (int32 Offset = 0; Offset < ColorCount; ++Offset)
			{
				if (ConflictCounts[Offset] < MinConflicts)
				{
					MinConflicts = ConflictCounts[Offset];
					ChosenColor = MinColorId + Offset;
					if (MinConflicts == 0)
					{
						break;
					}
				}
			}

			if (MinConflicts > 0)
			{
				Result.ConflictCount += MinConflicts;
			}

			Result.AssignedColors[BestNode] = ChosenColor;
			Result.MaxColorUsed = FMath::Max(Result.MaxColorUsed, ChosenColor);
			bColored[BestNode] = true;
			--RemainingUncolored;

			for (int32 Neighbor : Adj[BestNode])
			{
				if (!bColored[Neighbor])
				{
					NeighborPalette[Neighbor].Add(ChosenColor);
				}
			}
		}

		return Result;
	}

	TArray<TArray<FTransform>> SplitTransformsIntoBlendBuckets(
		const FBox& LocalMeshBounds,
		TConstArrayView<FTransform> Transforms,
		float PaddingCm)
	{
		TArray<TArray<FTransform>> Buckets;
		if (Transforms.Num() == 0)
		{
			return Buckets;
		}
		if (Transforms.Num() == 1 || !LocalMeshBounds.IsValid)
		{
			Buckets.Emplace(Transforms);
			return Buckets;
		}

		const int32 MaxBuckets = TerCustomStencil::MeshBlendIdMax - TerCustomStencil::MeshBlendFirstObjectId + 1;
		TArray<FTerMeshBlendColoringNode> Nodes;
		Nodes.Reserve(Transforms.Num());
		for (const FTransform& T : Transforms)
		{
			FTerMeshBlendColoringNode& Node = Nodes.AddDefaulted_GetRef();
			Node.WorldBounds = LocalMeshBounds.TransformBy(T);
			Node.PaddingCm = PaddingCm;
		}

		const FTerMeshBlendColoringResult Coloring = AssignMeshBlendIds(Nodes, 0, MaxBuckets - 1);

		TMap<int32, int32> ColorToBucketIndex;
		for (int32 i = 0; i < Transforms.Num(); ++i)
		{
			const int32 Color = Coloring.AssignedColors[i];
			int32* ExistingBucket = ColorToBucketIndex.Find(Color);
			if (ExistingBucket == nullptr)
			{
				const int32 NewIndex = Buckets.AddDefaulted();
				ColorToBucketIndex.Add(Color, NewIndex);
				Buckets[NewIndex].Add(Transforms[i]);
			}
			else
			{
				Buckets[*ExistingBucket].Add(Transforms[i]);
			}
		}

		return Buckets;
	}
}
