// Copyright Epic Games, Inc. All Rights Reserved.
#include "MapImport/MapRoadCenterlines.h"

namespace MapRoadCenterlines
{
	constexpr int32 DX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
	constexpr int32 DY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

	uint64 EdgeKey(int32 A, int32 B)
	{
		return (static_cast<uint64>(FMath::Min(A, B)) << 32) | static_cast<uint32>(FMath::Max(A, B));
	}

	void Simplify(const TArray<int32>& Chain, int32 A, int32 B, int32 Width,
		const TArray<float>& Distances, TBitArray<>& Keep)
	{
		const FVector2D Start(Chain[A] % Width, Chain[A] / Width);
		const FVector2D End(Chain[B] % Width, Chain[B] / Width);
		const FVector2D Delta = End - Start;
		double Worst = 0.75 * 0.75;
		int32 Split = INDEX_NONE;
		for (int32 I = A + 1; I < B; ++I)
		{
			const FVector2D Point(Chain[I] % Width, Chain[I] / Width);
			const double T = Delta.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - Start, Delta) / Delta.SizeSquared(), 0., 1.) : 0.;
			const double Error = FMath::Max(FVector2D::DistSquared(Point, Start + Delta * T),
				FMath::Square(Distances[Chain[I]] - FMath::Lerp(Distances[Chain[A]], Distances[Chain[B]], T)) * 0.25);
			if (Error > Worst) { Worst = Error; Split = I; }
		}
		if (Split != INDEX_NONE)
		{
			Keep[Split] = true;
			Simplify(Chain, A, Split, Width, Distances, Keep);
			Simplify(Chain, Split, B, Width, Distances, Keep);
		}
	}
}

TArray<FMapRoadPath> FMapRoadCenterlines::Extract(TConstArrayView<FColor> Pixels, FIntPoint Size,
	double CmPerPixel, double MinimumLengthCm, double SurfaceHeightCm)
{
	using namespace MapRoadCenterlines;
	TArray<FMapRoadPath> Paths;
	if (Size.X < 1 || Size.Y < 1 || static_cast<int64>(Size.X) * Size.Y != Pixels.Num()
		|| !FMath::IsFinite(CmPerPixel) || CmPerPixel <= 0) { return Paths; }
	// A zero border also handles roads that meet the edge of a cropped map.
	const int32 W = Size.X + 2, H = Size.Y + 2;
	TArray<uint8> Mask;
	Mask.Init(0, W * H);
	TArray<float> Distance;
	Distance.Init(0, W * H);
	for (int32 Y = 0; Y < Size.Y; ++Y)
	{
		for (int32 X = 0; X < Size.X; ++X)
		{
			const FColor P = Pixels[Y * Size.X + X];
			if (P.A && P.G > P.R && P.G > P.B)
			{
				Mask[(Y + 1) * W + X + 1] = 1;
				Distance[(Y + 1) * W + X + 1] = static_cast<float>(W + H);
			}
		}
	}
	// Chamfer distance supplies road widths before thinning removes the surface pixels.
	for (int32 Y = 1; Y + 1 < H; ++Y)
	{
		for (int32 X = 1; X + 1 < W; ++X)
		{
			const int32 I = Y * W + X;
			if (Mask[I]) { Distance[I] = FMath::Min(Distance[I], FMath::Min(FMath::Min(Distance[I-1], Distance[I-W]) + 1.f,
				FMath::Min(Distance[I-W-1], Distance[I-W+1]) + 1.41421356f)); }
		}
	}
	for (int32 Y = H - 2; Y > 0; --Y)
	{
		for (int32 X = W - 2; X > 0; --X)
		{
			const int32 I = Y * W + X;
			if (Mask[I]) { Distance[I] = FMath::Min(Distance[I], FMath::Min(FMath::Min(Distance[I+1], Distance[I+W]) + 1.f,
				FMath::Min(Distance[I+W-1], Distance[I+W+1]) + 1.41421356f)); }
		}
	}
	// Zhang-Suen topology-preserving thinning. Both subpasses remove pixels simultaneously.
	bool Changed;
	do
	{
		Changed = false;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			TArray<int32> Remove;
			for (int32 Y = 1; Y + 1 < H; ++Y)
			{
				for (int32 X = 1; X + 1 < W; ++X)
				{
					const int32 I = Y * W + X;
					if (!Mask[I]) { continue; }
					uint8 N[8];
					int32 Neighbors = 0, Transitions = 0;
					for (int32 K = 0; K < 8; ++K) { N[K] = Mask[I + DY[K] * W + DX[K]]; Neighbors += N[K]; }
					for (int32 K = 0; K < 8; ++K) { Transitions += !N[K] && N[(K+1)%8]; }
					const bool Protected = Pass == 0 ? (N[0] && N[2] && N[4]) || (N[2] && N[4] && N[6])
						: (N[0] && N[2] && N[6]) || (N[0] && N[4] && N[6]);
					if (Neighbors >= 2 && Neighbors <= 6 && Transitions == 1 && !Protected) { Remove.Add(I); }
				}
			}
			for (int32 I : Remove) { Mask[I] = 0; }
			Changed |= !Remove.IsEmpty();
		}
	} while (Changed);
	TArray<int32> Skeleton;
	for (int32 I = 0; I < Mask.Num(); ++I) { if (Mask[I]) { Skeleton.Add(I); } }
	auto Neighbors = [&](int32 I)
	{
		TArray<int32, TInlineAllocator<8>> Result;
		for (int32 K = 0; K < 8; ++K)
		{
			const int32 J = I + DY[K] * W + DX[K];
			if (!Mask[J]) { continue; }
			// Do not add a diagonal shortcut around an existing orthogonal connection.
			if ((K & 1) && (Mask[I + DY[K] * W] || Mask[I + DX[K]])) { continue; }
			Result.Add(J);
		}
		return Result;
	};
	TSet<uint64> Visited;
	auto Trace = [&](int32 Start, int32 Next)
	{
		TArray<int32> Chain{Start};
		int32 Previous = Start, Current = Next;
		double Length = 0;
		while (!Visited.Contains(EdgeKey(Previous, Current)))
		{
			Visited.Add(EdgeKey(Previous, Current));
			Length += (FMath::Abs(Previous - Current) == 1 || FMath::Abs(Previous - Current) == W) ? 1. : FMath::Sqrt(2.);
			Chain.Add(Current);
			const auto Adjacent = Neighbors(Current);
			if (Adjacent.Num() != 2 || Current == Start) { break; }
			const int32 Following = Adjacent[0] == Previous ? Adjacent[1] : Adjacent[0];
			Previous = Current; Current = Following;
		}
		if (Chain.Num() < 2 || Length * CmPerPixel < MinimumLengthCm) { return; }
		TBitArray<> Keep(false, Chain.Num());
		Keep[0] = true;
		Keep[Chain.Num()-1] = true;
		Simplify(Chain, 0, Chain.Num()-1, W, Distance, Keep);
		FMapRoadPath& Path = Paths.Emplace_GetRef();
		for (int32 I = 0; I < Chain.Num(); ++I)
		{
			if (!Keep[I]) { continue; }
			const double X = Chain[I] % W - 0.5;
			const double Y = Chain[I] / W - 0.5;
			Path.Points.Add(FVector((Size.X * 0.5 - X) * CmPerPixel, (Size.Y * 0.5 - Y) * CmPerPixel, SurfaceHeightCm));
			Path.Widths.Add(FMath::Max(1.0, (2.0 * Distance[Chain[I]] - 1.0) * CmPerPixel));
		}
	};
	for (int32 I : Skeleton)
	{
		const auto Adjacent = Neighbors(I);
		if (Adjacent.Num() != 2) { for (int32 J : Adjacent) { if (!Visited.Contains(EdgeKey(I,J))) { Trace(I,J); } } }
	}
	// Remaining unvisited edges belong to closed road loops.
	for (int32 I : Skeleton) { for (int32 J : Neighbors(I)) { if (!Visited.Contains(EdgeKey(I,J))) { Trace(I,J); } } }
	return Paths;
}
