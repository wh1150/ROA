// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerShantyLayout.h"

#include "HAL/PlatformTime.h"

namespace TerShanty
{
	// ---------------------------------------------------------------------------------------------------------------
	// Small helpers
	// ---------------------------------------------------------------------------------------------------------------

	uint32 HashCell(int32 Seed, int64 X, int64 Y, uint32 Salt)
	{
		uint64 H = 0x9E3779B97F4A7C15ull ^ (uint64)(uint32)Seed;
		auto Mix = [&H](uint64 V)
		{
			H ^= V + 0x9E3779B97F4A7C15ull + (H << 6) + (H >> 2);
			H *= 0xBF58476D1CE4E5B9ull;
			H ^= H >> 31;
		};
		Mix((uint64)X);
		Mix((uint64)Y);
		Mix((uint64)Salt);
		return (uint32)(H ^ (H >> 32));
	}

	static double Unit(uint32 H) { return (H & 0xFFFFFF) / double(0x1000000); }   // [0,1)

	double FPolygon2::Area() const
	{
		double A = 0.0;
		for (int32 i = 0, j = Points.Num() - 1; i < Points.Num(); j = i++)
		{
			A += Points[j].X * Points[i].Y - Points[i].X * Points[j].Y;
		}
		return FMath::Abs(A) * 0.5;
	}

	bool FPolygon2::Contains(const FVector2D& Q) const
	{
		bool bIn = false;
		for (int32 i = 0, j = Points.Num() - 1; i < Points.Num(); j = i++)
		{
			const FVector2D& A = Points[i];
			const FVector2D& B = Points[j];
			if ((A.Y > Q.Y) != (B.Y > Q.Y) && Q.X < (B.X - A.X) * (Q.Y - A.Y) / (B.Y - A.Y + 1e-12) + A.X)
			{
				bIn = !bIn;
			}
		}
		return bIn;
	}

	FBox2D FPolygon2::Bounds() const
	{
		FBox2D B(ForceInit);
		for (const FVector2D& P : Points) { B += P; }
		return B;
	}

	namespace
	{
		enum ECell : uint8 { Outside = 0, Free = 1, Road = 2, Detail = 3, Occupied = 4 };

		/** World-anchored classifier grid. */
		struct FGrid
		{
			int32 W = 0, H = 0;
			int64 OX = 0, OY = 0;   // world cell index of local (0,0)
			double Cell = 100.0;
			TArray<uint8> Kind;

			int32 Index(int32 X, int32 Y) const { return Y * W + X; }
			bool InRange(int32 X, int32 Y) const { return X >= 0 && Y >= 0 && X < W && Y < H; }
			FVector2D CellCenter(int32 X, int32 Y) const { return FVector2D((OX + X + 0.5) * Cell, (OY + Y + 0.5) * Cell); }
			FVector2D Corner(int32 X, int32 Y) const { return FVector2D((OX + X) * Cell, (OY + Y) * Cell); }
			FIntPoint ToCell(const FVector2D& P) const { return FIntPoint(FMath::FloorToInt(P.X / Cell - OX), FMath::FloorToInt(P.Y / Cell - OY)); }
		};

		const FIntPoint N4[4] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
		const FIntPoint N8[8] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1} };

		/** Smooth value noise in [-1, 1], world-anchored. */
		double ValueNoise(int32 Seed, double X, double Y, double Scale, uint32 Salt)
		{
			const double FX = X / Scale, FY = Y / Scale;
			const int64 IX = FMath::FloorToInt64(FX), IY = FMath::FloorToInt64(FY);
			const double TX = FX - IX, TY = FY - IY;
			const double SX = TX * TX * (3 - 2 * TX), SY = TY * TY * (3 - 2 * TY);
			auto V = [&](int64 A, int64 B) { return Unit(HashCell(Seed, A, B, Salt)) * 2.0 - 1.0; };
			const double A = FMath::Lerp(V(IX, IY), V(IX + 1, IY), SX);
			const double B = FMath::Lerp(V(IX, IY + 1), V(IX + 1, IY + 1), SX);
			return FMath::Lerp(A, B, SY);
		}

		// -----------------------------------------------------------------------------------------------------------
		// Outline tracing: boundary edges of a cell set chained into loops (grid corner coordinates).
		// -----------------------------------------------------------------------------------------------------------
		template <typename FInside>
		TArray<TArray<FIntPoint>> TraceLoops(int32 X0, int32 Y0, int32 X1, int32 Y1, FInside&& Inside)
		{
			// Directed boundary edges with the inside on the left (counter-clockwise loops).
			struct FEdge { FIntPoint A, B; bool bUsed = false; };
			TArray<FEdge> Edges;
			TMultiMap<int64, int32> FromCorner;
			auto Key = [](const FIntPoint& P) { return ((int64)P.X << 32) ^ (uint32)P.Y; };
			auto Add = [&](FIntPoint A, FIntPoint B) { FromCorner.Add(Key(A), Edges.Num()); Edges.Add({ A, B }); };
			for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				for (int32 X = X0; X <= X1; ++X)
				{
					if (!Inside(X, Y)) continue;
					if (!Inside(X, Y - 1)) Add({ X, Y }, { X + 1, Y });          // bottom, left -> right
					if (!Inside(X + 1, Y)) Add({ X + 1, Y }, { X + 1, Y + 1 });  // right, up
					if (!Inside(X, Y + 1)) Add({ X + 1, Y + 1 }, { X, Y + 1 });  // top, right -> left
					if (!Inside(X - 1, Y)) Add({ X, Y + 1 }, { X, Y });          // left, down
				}
			}
			TArray<TArray<FIntPoint>> Loops;
			for (int32 Start = 0; Start < Edges.Num(); ++Start)
			{
				if (Edges[Start].bUsed) continue;
				TArray<FIntPoint> Loop;
				int32 E = Start;
				int32 Guard = Edges.Num() + 1;
				while (E != INDEX_NONE && !Edges[E].bUsed && Guard-- > 0)
				{
					Edges[E].bUsed = true;
					Loop.Add(Edges[E].A);
					const FIntPoint End = Edges[E].B;
					const FIntPoint Dir = Edges[E].B - Edges[E].A;
					int32 Next = INDEX_NONE;
					// At a pinch corner prefer the left turn so loops stay simple.
					TArray<int32> Candidates;
					FromCorner.MultiFind(Key(End), Candidates);
					int32 BestScore = -10;
					for (int32 C : Candidates)
					{
						if (Edges[C].bUsed) continue;
						const FIntPoint D2 = Edges[C].B - Edges[C].A;
						const int32 Cross = Dir.X * D2.Y - Dir.Y * D2.X;   // >0 left turn
						const int32 Score = Cross > 0 ? 2 : (Cross == 0 ? 1 : 0);
						if (Score > BestScore) { BestScore = Score; Next = C; }
					}
					E = Next;
				}
				if (Loop.Num() >= 4) Loops.Add(MoveTemp(Loop));
			}
			return Loops;
		}

		double LoopArea(const TArray<FIntPoint>& L)
		{
			double A = 0;
			for (int32 i = 0, j = L.Num() - 1; i < L.Num(); j = i++) { A += (double)L[j].X * L[i].Y - (double)L[i].X * L[j].Y; }
			return A * 0.5;
		}

		void Rdp(const TArray<FVector2D>& P, int32 I0, int32 I1, double Tol, TArray<bool>& Keep)
		{
			if (I1 <= I0 + 1) return;
			const FVector2D A = P[I0], B = P[I1], AB = B - A;
			const double L2 = AB.SizeSquared();
			double Best = -1; int32 BestI = -1;
			for (int32 i = I0 + 1; i < I1; ++i)
			{
				const double T = L2 > 0 ? FMath::Clamp(FVector2D::DotProduct(P[i] - A, AB) / L2, 0.0, 1.0) : 0.0;
				const double D = FVector2D::Distance(P[i], A + AB * T);
				if (D > Best) { Best = D; BestI = i; }
			}
			if (Best > Tol)
			{
				Keep[BestI] = true;
				Rdp(P, I0, BestI, Tol, Keep);
				Rdp(P, BestI, I1, Tol, Keep);
			}
		}

		FPolygon2 Simplify(const FGrid& G, const TArray<FIntPoint>& Loop, double TolCells)
		{
			TArray<FVector2D> P;
			P.Reserve(Loop.Num() + 1);
			for (const FIntPoint& C : Loop) P.Add(G.Corner(C.X, C.Y));
			// Split the closed loop at its first point and the point farthest from it.
			int32 Far = 0; double FarD = -1;
			for (int32 i = 1; i < P.Num(); ++i) { const double D = FVector2D::DistSquared(P[i], P[0]); if (D > FarD) { FarD = D; Far = i; } }
			const FVector2D First = P[0];
			P.Add(First);
			TArray<bool> Keep; Keep.Init(false, P.Num());
			Keep[0] = Keep[Far] = Keep.Last() = true;
			const double Tol = TolCells * G.Cell;
			Rdp(P, 0, Far, Tol, Keep);
			Rdp(P, Far, P.Num() - 1, Tol, Keep);
			FPolygon2 Out;
			for (int32 i = 0; i < P.Num() - 1; ++i) { if (Keep[i]) Out.Points.Add(P[i]); }
			return Out;
		}

		// -----------------------------------------------------------------------------------------------------------
		// RegionMaskBuilder: classify cells and split the free space into road-separated areas.
		// -----------------------------------------------------------------------------------------------------------
		struct FRegionMaskBuilder
		{
			static void FillPolygon(FGrid& G, const FPolygon2& Poly, TFunctionRef<void(int32)> Set)
			{
				const FBox2D B = Poly.Bounds();
				const FIntPoint C0 = G.ToCell(B.Min), C1 = G.ToCell(B.Max);
				TArray<double> Xs;
				for (int32 Y = FMath::Max(0, C0.Y); Y <= FMath::Min(G.H - 1, C1.Y); ++Y)
				{
					const double WY = (G.OY + Y + 0.5) * G.Cell;
					Xs.Reset();
					for (int32 i = 0, j = Poly.Points.Num() - 1; i < Poly.Points.Num(); j = i++)
					{
						const FVector2D A = Poly.Points[i], Bp = Poly.Points[j];
						if ((A.Y > WY) != (Bp.Y > WY))
						{
							Xs.Add(A.X + (WY - A.Y) * (Bp.X - A.X) / (Bp.Y - A.Y));
						}
					}
					Xs.Sort();
					for (int32 k = 0; k + 1 < Xs.Num(); k += 2)
					{
						const int32 XA = FMath::Max(0, FMath::CeilToInt(Xs[k] / G.Cell - G.OX - 0.5));
						const int32 XB = FMath::Min(G.W - 1, FMath::FloorToInt(Xs[k + 1] / G.Cell - G.OX - 0.5));
						for (int32 X = XA; X <= XB; ++X) Set(G.Index(X, Y));
					}
				}
			}

			static void Build(FGrid& G, const FLayoutInput& In, FLayoutStats& Stats)
			{
				FBox2D B(ForceInit);
				for (const FPolygon2& Z : In.Zones) B += Z.Bounds();
				G.OX = FMath::FloorToInt64(B.Min.X / G.Cell) - 1;
				G.OY = FMath::FloorToInt64(B.Min.Y / G.Cell) - 1;
				G.W = (int32)(FMath::CeilToInt64(B.Max.X / G.Cell) - G.OX) + 2;
				G.H = (int32)(FMath::CeilToInt64(B.Max.Y / G.Cell) - G.OY) + 2;
				G.Kind.Init(Outside, G.W * G.H);

				for (const FPolygon2& Z : In.Zones) FillPolygon(G, Z, [&G](int32 I) { G.Kind[I] = Free; });
				for (const FBox2D& O : In.Occupied)
				{
					const FIntPoint C0 = G.ToCell(O.Min), C1 = G.ToCell(O.Max);
					for (int32 Y = FMath::Max(0, C0.Y); Y <= FMath::Min(G.H - 1, C1.Y); ++Y)
						for (int32 X = FMath::Max(0, C0.X); X <= FMath::Min(G.W - 1, C1.X); ++X)
							if (G.Kind[G.Index(X, Y)] != Outside) G.Kind[G.Index(X, Y)] = Occupied;
				}
				for (const FPolygon2& D : In.DetailZones) FillPolygon(G, D, [&G](int32 I) { if (G.Kind[I] != Outside) G.Kind[I] = Detail; });
				for (const FPolyline2& R : In.Roads)
				{
					const double HW = R.HalfWidth;
					for (int32 s = 0; s + 1 < R.Points.Num(); ++s)
					{
						const FVector2D A = R.Points[s], Bp = R.Points[s + 1], AB = Bp - A;
						const double L2 = AB.SizeSquared();
						FBox2D SB(ForceInit); SB += A; SB += Bp; SB = SB.ExpandBy(HW);
						const FIntPoint C0 = G.ToCell(SB.Min), C1 = G.ToCell(SB.Max);
						for (int32 Y = FMath::Max(0, C0.Y); Y <= FMath::Min(G.H - 1, C1.Y); ++Y)
						{
							for (int32 X = FMath::Max(0, C0.X); X <= FMath::Min(G.W - 1, C1.X); ++X)
							{
								const int32 I = G.Index(X, Y);
								if (G.Kind[I] == Outside || G.Kind[I] == Road) continue;
								const FVector2D Q = G.CellCenter(X, Y);
								const double T = L2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Q - A, AB) / L2, 0.0, 1.0) : 0.0;
								if (FVector2D::DistSquared(Q, A + AB * T) <= HW * HW) G.Kind[I] = Road;
							}
						}
					}
				}
				for (uint8 K : G.Kind)
				{
					Stats.FreeCells += K == Free; Stats.RoadCells += K == Road; Stats.DetailCells += K == Detail; Stats.OccupiedCells += K == Occupied;
				}
				Stats.GridW = G.W; Stats.GridH = G.H;
			}

			/** Road-separated free regions (4-connected). Returns per-cell area index (-1 if not free). */
			static TArray<int32> Areas(const FGrid& G, int32& OutCount, TArray<int32>& OutCellCount)
			{
				TArray<int32> Area; Area.Init(-1, G.W * G.H);
				TArray<int32> Stack;
				OutCount = 0;
				for (int32 I = 0; I < Area.Num(); ++I)
				{
					if (G.Kind[I] != Free || Area[I] >= 0) continue;
					const int32 Id = OutCount++;
					int32 Count = 0;
					Stack.Reset(); Stack.Add(I); Area[I] = Id;
					while (Stack.Num())
					{
						const int32 C = Stack.Pop(EAllowShrinking::No); ++Count;
						const int32 X = C % G.W, Y = C / G.W;
						for (const FIntPoint& D : N4)
						{
							const int32 NX = X + D.X, NY = Y + D.Y;
							if (!G.InRange(NX, NY)) continue;
							const int32 N = G.Index(NX, NY);
							if (G.Kind[N] == Free && Area[N] < 0) { Area[N] = Id; Stack.Add(N); }
						}
					}
					OutCellCount.Add(Count);
				}
				return Area;
			}
		};

		// -----------------------------------------------------------------------------------------------------------
		// ClusterGenerator: world-anchored jittered centres, weighted multi-source growth with noisy costs.
		// -----------------------------------------------------------------------------------------------------------
		struct FCenter { FVector2D P; int32 Cell = -1; double Weight = 1.0; int32 ClusterId = 0; };

		struct FClusterGenerator
		{
			static TArray<FCenter> Centers(const FGrid& G, const FLayoutParams& Pr, const TArray<int32>& Area, const TArray<int32>& AreaCells)
			{
				TArray<FCenter> Out;
				const double S = FMath::Max(400.0, Pr.ClusterSpacing);
				const double Jit = FMath::Clamp(Pr.ClusterSizeJitter, 0.0, 1.0);
				const FVector2D Min = G.Corner(0, 0), Max = G.Corner(G.W, G.H);
				const int64 IX0 = FMath::FloorToInt64(Min.X / S), IX1 = FMath::FloorToInt64(Max.X / S);
				const int64 IY0 = FMath::FloorToInt64(Min.Y / S), IY1 = FMath::FloorToInt64(Max.Y / S);
				const int32 SearchR = FMath::Max(1, FMath::RoundToInt(S * 0.3 / G.Cell));
				TArray<bool> AreaHasCenter; AreaHasCenter.Init(false, AreaCells.Num());
				for (int64 IY = IY0; IY <= IY1; ++IY)
				{
					for (int64 IX = IX0; IX <= IX1; ++IX)
					{
						const uint32 H = HashCell(Pr.Seed, IX, IY, 11);
						const double Amp = 0.30 + 0.45 * Jit;   // fraction of the spacing
						FVector2D P((IX + 0.5 + (Unit(H) - 0.5) * 2.0 * Amp) * S, (IY + 0.5 + (Unit(H >> 7 ^ 0x5bd1e995) - 0.5) * 2.0 * Amp) * S);
						FIntPoint C = G.ToCell(P);
						int32 Found = -1;
						if (G.InRange(C.X, C.Y) && G.Kind[G.Index(C.X, C.Y)] == Free) Found = G.Index(C.X, C.Y);
						for (int32 R = 1; Found < 0 && R <= SearchR; ++R)
						{
							for (int32 DY = -R; DY <= R && Found < 0; ++DY)
								for (int32 DX = -R; DX <= R && Found < 0; ++DX)
								{
									if (FMath::Max(FMath::Abs(DX), FMath::Abs(DY)) != R) continue;
									const int32 X = C.X + DX, Y = C.Y + DY;
									if (G.InRange(X, Y) && G.Kind[G.Index(X, Y)] == Free) Found = G.Index(X, Y);
								}
						}
						if (Found < 0) continue;
						FCenter Ce;
						Ce.Cell = Found;
						Ce.P = G.CellCenter(Found % G.W, Found / G.W);
						Ce.Weight = FMath::Max(0.45, 1.0 + Jit * 0.6 * (Unit(HashCell(Pr.Seed, IX, IY, 12)) * 2.0 - 1.0));
						Ce.ClusterId = (int32)(HashCell(Pr.Seed, IX, IY, 13) & 0x7FFFFFFF);
						Out.Add(Ce);
						AreaHasCenter[Area[Found]] = true;
					}
				}
				// A road-cut area big enough for a block but missed by the lattice gets one centre at its middle cell.
				const double CellArea = G.Cell * G.Cell;
				for (int32 A = 0; A < AreaCells.Num(); ++A)
				{
					if (AreaHasCenter[A] || AreaCells[A] * CellArea < Pr.MinimumBlockArea) continue;
					FVector2D Sum(0, 0); int32 N = 0;
					for (int32 I = 0; I < Area.Num(); ++I) if (Area[I] == A) { Sum += G.CellCenter(I % G.W, I / G.W); ++N; }
					const FVector2D Mid = Sum / FMath::Max(1, N);
					int32 Best = -1; double BestD = TNumericLimits<double>::Max();
					for (int32 I = 0; I < Area.Num(); ++I)
						if (Area[I] == A) { const double D = FVector2D::DistSquared(G.CellCenter(I % G.W, I / G.W), Mid); if (D < BestD) { BestD = D; Best = I; } }
					FCenter Ce; Ce.Cell = Best; Ce.P = G.CellCenter(Best % G.W, Best / G.W);
					const FIntPoint WC(G.OX + Best % G.W, G.OY + Best / G.W);
					Ce.ClusterId = (int32)(HashCell(Pr.Seed, WC.X, WC.Y, 14) & 0x7FFFFFFF);
					Out.Add(Ce);
				}
				return Out;
			}

			/** Multiplicatively weighted multi-source Dijkstra over free cells: O(N log N), each cell settled once. */
			static TArray<int32> Grow(const FGrid& G, const FLayoutParams& Pr, const TArray<FCenter>& Centers)
			{
				const int32 N = G.W * G.H;
				TArray<int32> Label; Label.Init(-1, N);
				TArray<float> Cost; Cost.Init(TNumericLimits<float>::Max(), N);
				TArray<float> Noise; Noise.SetNumUninitialized(N);
				const double Irr = FMath::Clamp(Pr.BlockShapeIrregularity, 0.0, 1.0);
				const double S = FMath::Max(400.0, Pr.ClusterSpacing);
				for (int32 I = 0; I < N; ++I)
				{
					if (G.Kind[I] != Free) { Noise[I] = 1.f; continue; }
					const FVector2D P = G.CellCenter(I % G.W, I / G.W);
					const double V = 0.7 * ValueNoise(Pr.Seed, P.X, P.Y, S * 0.45, 21) + 0.3 * ValueNoise(Pr.Seed, P.X, P.Y, S * 0.15, 22);
					Noise[I] = (float)FMath::Max(0.25, 1.0 + 1.4 * Irr * V);
				}
				struct FItem { float C; int32 I; int32 L; };
				auto Less = [](const FItem& A, const FItem& B) { return A.C < B.C; };
				TArray<FItem> Heap;
				for (int32 k = 0; k < Centers.Num(); ++k)
				{
					Cost[Centers[k].Cell] = 0.f;
					Heap.HeapPush({ 0.f, Centers[k].Cell, k }, Less);
				}
				while (Heap.Num())
				{
					FItem It; Heap.HeapPop(It, Less, EAllowShrinking::No);
					if (Label[It.I] >= 0) continue;
					Label[It.I] = It.L;
					const int32 X = It.I % G.W, Y = It.I / G.W;
					const double W = Centers[It.L].Weight;
					for (const FIntPoint& D : N8)
					{
						const int32 NX = X + D.X, NY = Y + D.Y;
						if (!G.InRange(NX, NY)) continue;
						const int32 NI = G.Index(NX, NY);
						if (G.Kind[NI] != Free || Label[NI] >= 0) continue;
						// Diagonal steps across a blocked corner would leak through roads; require both orthogonals free.
						if (D.X != 0 && D.Y != 0 && (G.Kind[G.Index(X + D.X, Y)] != Free || G.Kind[G.Index(X, Y + D.Y)] != Free)) continue;
						const double Step = (D.X != 0 && D.Y != 0) ? UE_SQRT_2 : 1.0;
						const float C = It.C + (float)(Step * 0.5 * (Noise[It.I] + Noise[NI]) / W);
						if (C < Cost[NI]) { Cost[NI] = C; Heap.HeapPush({ C, NI, It.L }, Less); }
					}
				}
				return Label;
			}

			/** Give the cells of too-small clusters to their neighbours (breadth-first, O(N)). */
			static int32 MergeSmall(const FGrid& G, const FLayoutParams& Pr, TArray<int32>& Label, int32 NumLabels)
			{
				const double CellArea = G.Cell * G.Cell;
				int32 Merged = 0;
				for (int32 Pass = 0; Pass < 3; ++Pass)
				{
					TArray<int32> Count; Count.Init(0, NumLabels);
					for (int32 L : Label) if (L >= 0) ++Count[L];
					TArray<bool> Small; Small.Init(false, NumLabels);
					int32 NumSmall = 0;
					for (int32 L = 0; L < NumLabels; ++L)
						if (Count[L] > 0 && Count[L] * CellArea < Pr.MinimumBlockArea * 1.25) { Small[L] = true; ++NumSmall; }
					if (!NumSmall) break;
					Merged += NumSmall;
					TArray<int32> Queue;
					for (int32 I = 0; I < Label.Num(); ++I)
						if (Label[I] >= 0 && Small[Label[I]]) Label[I] = -2;   // to be refilled
					for (int32 I = 0; I < Label.Num(); ++I)
					{
						if (Label[I] < 0) continue;
						const int32 X = I % G.W, Y = I / G.W;
						for (const FIntPoint& D : N4)
						{
							const int32 NX = X + D.X, NY = Y + D.Y;
							if (G.InRange(NX, NY) && Label[G.Index(NX, NY)] == -2) { Queue.Add(I); break; }
						}
					}
					for (int32 Q = 0; Q < Queue.Num(); ++Q)
					{
						const int32 I = Queue[Q];
						const int32 X = I % G.W, Y = I / G.W;
						for (const FIntPoint& D : N4)
						{
							const int32 NX = X + D.X, NY = Y + D.Y;
							if (!G.InRange(NX, NY)) continue;
							const int32 NI = G.Index(NX, NY);
							if (Label[NI] == -2) { Label[NI] = Label[I]; Queue.Add(NI); }
						}
					}
					for (int32& L : Label) if (L == -2) L = -1;   // isolated small area: left as vacant land
				}
				return Merged;
			}
		};

		// -----------------------------------------------------------------------------------------------------------
		// AlleyNetworkBuilder: alleys along cluster interfaces (and along the zone edge), components, road connection.
		// -----------------------------------------------------------------------------------------------------------
		struct FAlleyNetworkBuilder
		{
			TArray<uint8> IsInterface;   // centre-line cells
			TArray<uint8> IsAlley;
			TArray<int32> Component;     // alley component per alley cell
			TArray<bool> ComponentRoad;  // per component: touches a road
			TArray<bool> ComponentEdge;  // per component: touches open ground outside the zone

			void Build(const FGrid& G, const FLayoutParams& Pr, const TArray<int32>& Label, FLayoutStats& Stats)
			{
				const int32 N = G.W * G.H;
				IsInterface.Init(0, N);
				IsAlley.Init(0, N);
				Component.Init(-1, N);
				TArray<float> Dist; Dist.Init(TNumericLimits<float>::Max(), N);
				struct FItem { float C; int32 I; };
				auto Less = [](const FItem& A, const FItem& B) { return A.C < B.C; };
				TArray<FItem> Heap;
				for (int32 I = 0; I < N; ++I)
				{
					if (G.Kind[I] != Free) continue;
					const int32 X = I % G.W, Y = I / G.W;
					bool bInterface = false;
					for (const FIntPoint& D : N4)
					{
						const int32 NX = X + D.X, NY = Y + D.Y;
						if (!G.InRange(NX, NY)) { bInterface |= Pr.EdgeAlley > 0; continue; }
						const int32 NI = G.Index(NX, NY);
						if (G.Kind[NI] == Free && Label[NI] != Label[I]) bInterface = true;
						if (G.Kind[NI] == Outside && Pr.EdgeAlley > 0) bInterface = true;
					}
					if (bInterface)
					{
						IsInterface[I] = 1;
						Dist[I] = 0.5f;
						Heap.HeapPush({ 0.5f, I }, Less);
					}
				}
				// Bounded Dijkstra from the interface cells: only cells within half an alley width are touched.
				const float HalfW = (float)(FMath::Max(Pr.AlleyWidth, Pr.MinimumAlleyWidth) * 0.5 / G.Cell);
				while (Heap.Num())
				{
					FItem It; Heap.HeapPop(It, Less, EAllowShrinking::No);
					if (It.C > Dist[It.I]) continue;
					IsAlley[It.I] = 1;
					const int32 X = It.I % G.W, Y = It.I / G.W;
					for (const FIntPoint& D : N8)
					{
						const int32 NX = X + D.X, NY = Y + D.Y;
						if (!G.InRange(NX, NY)) continue;
						const int32 NI = G.Index(NX, NY);
						if (G.Kind[NI] != Free) continue;
						const float C = It.C + ((D.X != 0 && D.Y != 0) ? (float)UE_SQRT_2 : 1.f);
						if (C <= HalfW && C < Dist[NI]) { Dist[NI] = C; Heap.HeapPush({ C, NI }, Less); }
					}
				}
				// Components (8-connected) and their road contact.
				TArray<int32> Stack;
				int32 NumComp = 0;
				for (int32 I = 0; I < N; ++I)
				{
					if (!IsAlley[I] || Component[I] >= 0) continue;
					const int32 Id = NumComp++;
					bool bRoad = false, bEdge = false;
					Stack.Reset(); Stack.Add(I); Component[I] = Id;
					while (Stack.Num())
					{
						const int32 C = Stack.Pop(EAllowShrinking::No);
						const int32 X = C % G.W, Y = C / G.W;
						for (const FIntPoint& D : N8)
						{
							const int32 NX = X + D.X, NY = Y + D.Y;
							if (!G.InRange(NX, NY)) continue;
							const int32 NI = G.Index(NX, NY);
							if (G.Kind[NI] == Road) bRoad = true;
							if (G.Kind[NI] == Outside) bEdge = true;
							if (IsAlley[NI] && Component[NI] < 0) { Component[NI] = Id; Stack.Add(NI); }
						}
					}
					ComponentRoad.Add(bRoad);
					ComponentEdge.Add(bEdge);
				}
				for (uint8 A : IsAlley) Stats.AlleyCells += A;
				Stats.AlleyComponents = NumComp;
				for (bool B : ComponentRoad) Stats.IsolatedAlleyComponents += !B;
			}
		};

		// -----------------------------------------------------------------------------------------------------------
		// ParcelGenerator + HousePlacementSolver: houses along the block edges that face an alley or a road (so every
		// house has a frontage), checked with the real rotated footprint, the fence line, slope / foundation limits
		// and a walk from the door to the road network over free ground.
		// -----------------------------------------------------------------------------------------------------------
		struct FHousePlacementSolver
		{
			const FGrid& G; const FLayoutParams& Pr; const FLayoutInput& In;
			const TArray<uint8>& BlockMask; const TArray<int32>& Piece; const TArray<float>& Inscribed;
			const FAlleyNetworkBuilder& Alleys;
			TArray<int8> Occ;   // 1 house (+ half spacing), -1 kept free in front of a door
			double AvgArea = 1.0, MedDepth = 600.0, TotalWeight = 0.0;

			FHousePlacementSolver(const FGrid& InG, const FLayoutParams& InPr, const FLayoutInput& InIn, const TArray<uint8>& InMask,
				const TArray<int32>& InPiece, const TArray<float>& InInscribed, const FAlleyNetworkBuilder& InAlleys)
				: G(InG), Pr(InPr), In(InIn), BlockMask(InMask), Piece(InPiece), Inscribed(InInscribed), Alleys(InAlleys)
			{
				Occ.Init(0, G.W * G.H);
				TArray<double> Depths; double Sum = 0;
				for (const FHouseTypeInfo& T : In.HouseTypes)
				{
					const FVector2D S = T.Footprint.GetSize();
					Sum += S.X * S.Y;
					Depths.Add(FMath::Abs(T.Front.X) * S.X + FMath::Abs(T.Front.Y) * S.Y);
					TotalWeight += FMath::Max(0.0, T.Weight);
				}
				AvgArea = FMath::Max(1.0, Sum / FMath::Max(1, In.HouseTypes.Num()));
				Depths.Sort();
				if (Depths.Num()) MedDepth = Depths[Depths.Num() / 2];
			}

			bool IsAccess(int32 I) const
			{
				if (G.Kind[I] == Road) return true;
				if (!Alleys.IsAlley[I]) return false;
				const int32 C = Alleys.Component[I];
				return C >= 0 && (Alleys.ComponentRoad[C] || (Pr.AccessMode == 1 && Alleys.ComponentEdge[C]));
			}
			bool InBlock(int32 I, int32 P) const { return BlockMask[I] && Piece[I] == P; }

			/** Calls Fn(cell index or -1 if off grid) for cells whose centre lies in the rotated box (expanded by E). */
			template <typename F>
			void ForCells(const FVector2D& O, const FVector2D& Ax, const FVector2D& Ay, const FBox2D& Box, double E, F&& Fn) const
			{
				FBox2D WB(ForceInit);
				for (int32 k = 0; k < 4; ++k)
				{
					const FVector2D L((k & 1) ? Box.Max.X + E : Box.Min.X - E, (k & 2) ? Box.Max.Y + E : Box.Min.Y - E);
					WB += O + Ax * L.X + Ay * L.Y;
				}
				const FIntPoint C0 = G.ToCell(WB.Min), C1 = G.ToCell(WB.Max);
				for (int32 Y = C0.Y; Y <= C1.Y; ++Y)
				{
					for (int32 X = C0.X; X <= C1.X; ++X)
					{
						const FVector2D D = G.CellCenter(X, Y) - O;
						const double LX = FVector2D::DotProduct(D, Ax), LY = FVector2D::DotProduct(D, Ay);
						if (LX < Box.Min.X - E || LX > Box.Max.X + E || LY < Box.Min.Y - E || LY > Box.Max.Y + E) continue;
						Fn(G.InRange(X, Y) ? G.Index(X, Y) : -1);
					}
				}
			}

			/** Steps from Start to a road / valid alley over free block ground (4-connected), -1 if none. */
			int32 WalkToAccess(int32 Start, int32 P, TArray<int32>* Path=nullptr) const
			{
				if (Start < 0) return -1;
				if (IsAccess(Start)) { if(Path) Path->Add(Start); return 0; }
				TMap<int32,int32> Parent;
				TMap<int32, int32> Seen; TArray<int32> Q; Q.Add(Start); Seen.Add(Start, 0);
				for (int32 h = 0; h < Q.Num() && h < 20000; ++h)
				{
					const int32 I = Q[h]; const int32 D = Seen[I];
					const int32 X = I % G.W, Y = I / G.W;
					for (const FIntPoint& Dd : N4)
					{
						const int32 NX = X + Dd.X, NY = Y + Dd.Y;
						if (!G.InRange(NX, NY)) continue;
						const int32 NI = G.Index(NX, NY);
						if (Seen.Contains(NI)) continue;
						if (IsAccess(NI))
                        {
                            if(Path)
                            {
                                Path->Add(NI);
                                for(int32 Cell=I;;Cell=Parent.FindChecked(Cell))
                                { Path->Add(Cell); if(Cell==Start) break; }
                            }
                            return D+1;
                        }
						if (InBlock(NI, P) && Occ[NI] <= 0) { if(Path) Parent.Add(NI,I); Seen.Add(NI, D + 1); Q.Add(NI); }
					}
				}
				return -1;
			}

			const FHouseTypeInfo& PickType(int32 ClusterId, int32 Slot, int32 Try) const
			{
				double U = Unit(HashCell(Pr.Seed, ClusterId, Slot * 8 + Try, 64)) * TotalWeight;
				for (const FHouseTypeInfo& T : In.HouseTypes) { U -= FMath::Max(0.0, T.Weight); if (U <= 0) return T; }
				return In.HouseTypes.Last();
			}

			void PlaceBlock(FBlock& B, int32 P, FLayoutResult& R)
			{
				const TArray<FVector2D>& Pts = B.Outline.Points;
				if (Pts.Num() < 3) return;
				// Target 5..6 by default; fewer when the usable area (block minus yard, alley side and entrance space) is small.
				const uint32 HB = HashCell(Pr.Seed, B.ClusterId, 0, 61);
				const int32 Span = FMath::Max(0, Pr.HouseCountMax - Pr.HouseCountMin);
				int32 Target = Pr.HouseCountMin + (Span > 0 ? (int32)(HB % (uint32)(Span + 1)) : 0);
				const int32 ByArea = FMath::FloorToInt(B.AreaCm2 * 0.55 / AvgArea);
				Target = FMath::Clamp(FMath::Min(Target, ByArea), 1, FMath::Max(1, Pr.HouseCountMax));
				B.HouseTarget = Target;
				R.Stats.HouseTargetSum += Target;

				double SA = 0;
				for (int32 i = 0, j = Pts.Num() - 1; i < Pts.Num(); j = i++) SA += Pts[j].X * Pts[i].Y - Pts[i].X * Pts[j].Y;
				const double Side = SA >= 0 ? 1.0 : -1.0;

				struct FEdge { FVector2D A, T, N; double L; bool bRoad; };
				TArray<FEdge> Edges;
				for (int32 i = 0; i < Pts.Num(); ++i)
				{
					const FVector2D A = Pts[i], Bp = Pts[(i + 1) % Pts.Num()];
					const double L = FVector2D::Distance(A, Bp);
					if (L < 250.0) continue;
					const FVector2D T = (Bp - A) / L;
					const FVector2D N = FVector2D(T.Y, -T.X) * Side;
					bool bFront = false, bRoad = false;
					for (double f : { 0.25, 0.5, 0.75 })
					{
						for (double o : { 1.0, 2.0 })
						{
							const FIntPoint C = G.ToCell(A + T * (L * f) + N * (G.Cell * o));
							if (!G.InRange(C.X, C.Y)) continue;
							const int32 I = G.Index(C.X, C.Y);
							if (IsAccess(I)) { bFront = true; bRoad |= G.Kind[I] == Road; }
						}
					}
					if (bFront) Edges.Add({ A, T, N, L, bRoad });
				}
				Edges.Sort([](const FEdge& X, const FEdge& Y) { return X.L > Y.L; });

				int32 Placed = 0, Slot = 0;
				for (int32 Pass = 0; Pass < 2 && Placed < Target; ++Pass)
				{
					// Pass 1: a second row behind the first, reached through the yard (the walk check decides).
					const double Extra = Pass == 0 ? 0.0 : MedDepth + Pr.MinimumHouseSpacing + Pr.DoorClearance;
					for (const FEdge& E : Edges)
					{
						double S = 60.0;
						int32 Previous = INDEX_NONE;
						while (S < E.L - 200.0 && Placed < Target)
						{
							bool bDone = false;
							for (int32 k = 0; k < 6 && !bDone; ++k)
							{
								const FHouseTypeInfo& T = PickType(B.ClusterId, Slot * 16 + FMath::FloorToInt(S / 100.0) + Pass * 7, k);
								if (Pr.bGenerateAreaInfrastructure && Previous != INDEX_NONE && R.Houses[Previous].TypeIndex == T.Index) continue;
								const FVector2D Sz = T.Footprint.GetSize();
								const double Depth = FMath::Abs(T.Front.X) * Sz.X + FMath::Abs(T.Front.Y) * Sz.Y;
								const double Width = FMath::Abs(T.Front.Y) * Sz.X + FMath::Abs(T.Front.X) * Sz.Y;
								if (S + Width > E.L - 40.0) continue;
								const double Jit = (Unit(HashCell(Pr.Seed, B.ClusterId, Slot * 8 + k, 62)) * 2.0 - 1.0) * Pr.HouseRotationJitter;
								const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(E.N.Y, E.N.X) - FMath::Atan2(T.Front.Y, T.Front.X)) + Jit;
								const double Setback = Pr.FenceOffset + Pr.DoorClearance + (E.bRoad ? Pr.HouseRoadSetback : 0.0) + Extra;
								const FVector2D Cw = E.A + E.T * (S + Width * 0.5) - E.N * (Setback + Depth * 0.5);
								const double C = FMath::Cos(FMath::DegreesToRadians(Yaw)), Sn = FMath::Sin(FMath::DegreesToRadians(Yaw));
								const FVector2D Ax(C, Sn), Ay(-Sn, C);
								const FVector2D Lc = T.Footprint.GetCenter();
								const FVector2D O = Cw - (Ax * Lc.X + Ay * Lc.Y);
								EHouseFail Why = EHouseFail::Fit;
								FHouse H;
								if (TryHouse(P, T, O, Ax, Ay, H, Why,R.AccessCells))
								{
									H.Yaw = Yaw;
									H.ClusterId = B.ClusterId;
									H.HouseId = (int32)(HashCell(Pr.Seed, B.ClusterId, Slot, 63) & 0x7FFFFFFF);
									if (Pr.bGenerateAreaInfrastructure && Pass == 0 && Previous != INDEX_NONE)
                                    {
                                        double Begin = -DBL_MAX, End = DBL_MAX;
                                        for (const FVector2D& Q : R.Houses[Previous].Corners) Begin = FMath::Max(Begin, (Q - E.A) | E.T);
                                        for (const FVector2D& Q : H.Corners) End = FMath::Min(End, (Q - E.A) | E.T);
                                        if (End - Begin > 35)
                                        {
                                            const FVector2D Base = E.A - E.N * Pr.FenceOffset;
                                            R.FrontageGaps.Emplace(Base + E.T * (Begin + 5), Base + E.T * (End - 5));
                                        }
                                    }
                                    Previous = R.Houses.Add(H);
									++Placed; ++Slot;
									S += Width + Pr.MinimumHouseSpacing;
									bDone = true;
								}
								else
								{
									switch (Why)
									{
									case EHouseFail::Fit: ++R.Stats.FailFit; break;
									case EHouseFail::Slope: ++R.Stats.FailSlope; R.FailedHouses.Add({ Cw, Why }); break;
									case EHouseFail::Foundation: ++R.Stats.FailFoundation; R.FailedHouses.Add({ Cw, Why }); break;
									case EHouseFail::NoGround: ++R.Stats.FailNoGround; break;
									case EHouseFail::Access: ++R.Stats.FailAccess; R.FailedHouses.Add({ Cw, Why }); break;
									}
								}
							}
							if (!bDone) S += 150.0;
						}
					}
				}
				B.HousesPlaced = Placed;
				R.Stats.Houses += Placed;
				R.Stats.BlocksWithHouses += Placed > 0;
				R.Stats.BlocksTargetMet += Placed >= Target;
			}

			bool TryHouse(int32 P, const FHouseTypeInfo& T, const FVector2D& O, const FVector2D& Ax, const FVector2D& Ay, FHouse& H, EHouseFail& Why,TSet<FIntPoint>& AccessCells)
			{
				// Footprint plus half the spacing on free cells of this block; the footprint itself inside the fence line.
				bool bOk = true;
				const double Half = Pr.MinimumHouseSpacing * 0.5;
				const float FenceCells = (float)((Pr.FenceOffset + 40.0) / G.Cell);
				ForCells(O, Ax, Ay, T.Footprint, Half, [&](int32 I) { if (I < 0 || !InBlock(I, P) || Occ[I] != 0) bOk = false; });
				// Cells are only tested at their centres: test other houses one cell wider so thin overlaps cannot slip through.
				if (bOk) ForCells(O, Ax, Ay, T.Footprint, Half + G.Cell * 0.75, [&](int32 I) { if (I >= 0 && Occ[I] > 0) bOk = false; });
				if (bOk) ForCells(O, Ax, Ay, T.Footprint, 0.0, [&](int32 I) { if (I < 0 || Inscribed[I] < FenceCells) bOk = false; });
				if (!bOk) { Why = EHouseFail::Fit; return false; }
				// The door and the free spot in front of it.
				const FVector2D Door2 = O + Ax * T.Door.X + Ay * T.Door.Y;
				const FVector2D FrontW = Ax * T.Front.X + Ay * T.Front.Y;
				const FVector2D Out2 = Door2 + FrontW * (Pr.DoorClearance * 0.6);
				const FIntPoint OC = G.ToCell(Out2);
				const int32 OutI = G.InRange(OC.X, OC.Y) ? G.Index(OC.X, OC.Y) : -1;
				if (OutI < 0 || !((InBlock(OutI, P) && Occ[OutI] == 0) || IsAccess(OutI))) { Why = EHouseFail::Fit; return false; }
				// Ground under the corners and the centre.
				double Zmin = TNumericLimits<double>::Max(), Zmax = -TNumericLimits<double>::Max();
				for (int32 k = 0; k < 5; ++k)
				{
					const FVector2D L = k < 4 ? FVector2D((k & 1) ? T.Footprint.Max.X : T.Footprint.Min.X, (k & 2) ? T.Footprint.Max.Y : T.Footprint.Min.Y) : T.Footprint.GetCenter();
					const FVector2D W = O + Ax * L.X + Ay * L.Y;
					const TOptional<double> Z = In.GroundZ ? In.GroundZ(W.X, W.Y) : TOptional<double>(In.ZoneZ);
					if (!Z.IsSet()) { Why = EHouseFail::NoGround; return false; }
					Zmin = FMath::Min(Zmin, Z.GetValue()); Zmax = FMath::Max(Zmax, Z.GetValue());
				}
				const double SlopeDeg = FMath::RadiansToDegrees(FMath::Atan2(Zmax - Zmin, FMath::Max(1.0, T.Footprint.GetSize().Size())));
				if (SlopeDeg > Pr.MaxHouseSlope) { Why = EHouseFail::Slope; return false; }
				if (Zmax - Zmin > Pr.MaxFoundationHeight) { Why = EHouseFail::Foundation; return false; }
				// Walk from the door to a road or a valid alley over free ground (before this house is stamped).
				TArray<int32> Marked, Route;
                if(Pr.bGenerateAreaInfrastructure)
                    ForCells(O,Ax,Ay,T.Footprint,Half,[&](int32 I){if(I>=0 && I!=OutI && Occ[I]==0){Occ[I]=1;Marked.Add(I);}});
                const int32 Steps = WalkToAccess(OutI,P,Pr.bGenerateAreaInfrastructure?&Route:nullptr);
                for(int32 I:Marked) Occ[I]=0;
				if (Steps < 0) { Why = EHouseFail::Access; return false; }

				ForCells(O, Ax, Ay, T.Footprint, Half, [&](int32 I) { if (I >= 0) Occ[I] = 1; });
				const int32 R2 = FMath::Max(1, FMath::RoundToInt(Pr.DoorClearance * 0.5 / G.Cell));
				for (int32 dy = -R2; dy <= R2; ++dy)
					for (int32 dx = -R2; dx <= R2; ++dx)
						if (G.InRange(OC.X + dx, OC.Y + dy) && Occ[G.Index(OC.X + dx, OC.Y + dy)] == 0) Occ[G.Index(OC.X + dx, OC.Y + dy)] = -1;

				for(int32 I:Route)
                {
                    if(Occ[I]==0) Occ[I]=-1;
                    AccessCells.Add(FIntPoint(G.OX+I%G.W,G.OY+I/G.W));
                }
                H.TypeIndex = T.Index;
				H.Location = FVector(O, Zmax);
				const FVector2D Lk[4] = { { T.Footprint.Min.X, T.Footprint.Min.Y }, { T.Footprint.Max.X, T.Footprint.Min.Y },
				                          { T.Footprint.Max.X, T.Footprint.Max.Y }, { T.Footprint.Min.X, T.Footprint.Max.Y } };
				for (int32 k = 0; k < 4; ++k) H.Corners[k] = O + Ax * Lk[k].X + Ay * Lk[k].Y;
				H.Door = FVector(Door2, Zmax);
				H.DoorOutside = FVector(Out2, Zmax);
				const FVector2D DW = O + Ax * T.DropWire.X + Ay * T.DropWire.Y;
				H.DropWire = FVector(DW, Zmax + T.DropWire.Z);
				H.Foundation = (Zmax - Zmin) + 40.0;
				H.bAccessible = true;
				H.AccessSteps = Steps;
				return true;
			}
		};

		/** Chamfer (3-4) distance to the nearest cell outside the mask, in cells. Two passes, O(N). */
		TArray<float> DistanceInside(const FGrid& G, const TArray<uint8>& Mask)
		{
			const int32 N = G.W * G.H;
			TArray<float> D; D.SetNumUninitialized(N);
			for (int32 I = 0; I < N; ++I) D[I] = Mask[I] ? 1e9f : 0.f;
			auto At = [&](int32 X, int32 Y) { return G.InRange(X, Y) ? D[G.Index(X, Y)] : 0.f; };
			for (int32 Y = 0; Y < G.H; ++Y)
				for (int32 X = 0; X < G.W; ++X)
				{
					float& V = D[G.Index(X, Y)];
					if (V == 0.f) continue;
					V = FMath::Min(V, FMath::Min(At(X - 1, Y) + 1.f, At(X, Y - 1) + 1.f));
					V = FMath::Min(V, FMath::Min(At(X - 1, Y - 1) + 1.4142f, At(X + 1, Y - 1) + 1.4142f));
				}
			for (int32 Y = G.H - 1; Y >= 0; --Y)
				for (int32 X = G.W - 1; X >= 0; --X)
				{
					float& V = D[G.Index(X, Y)];
					if (V == 0.f) continue;
					V = FMath::Min(V, FMath::Min(At(X + 1, Y) + 1.f, At(X, Y + 1) + 1.f));
					V = FMath::Min(V, FMath::Min(At(X + 1, Y + 1) + 1.4142f, At(X - 1, Y + 1) + 1.4142f));
				}
			return D;
		}
	}

	// ---------------------------------------------------------------------------------------------------------------
	FLayoutResult BuildLayout(const FLayoutInput& In, const FLayoutParams& Pr, bool bWantMaskOutlines)
	{
		const double T0 = FPlatformTime::Seconds();
		FLayoutResult R;
		if (In.Zones.Num() == 0) return R;

		FGrid G;
		G.Cell = FMath::Max(25.0, Pr.CellSize);
		FRegionMaskBuilder::Build(G, In, R.Stats);
		const int32 N = G.W * G.H;
		if (N <= 0 || N > 40'000'000) return R;   // ~6 km^2 at 1 m: refuse instead of eating memory

		int32 NumAreas = 0;
		TArray<int32> AreaCells;
		const TArray<int32> Area = FRegionMaskBuilder::Areas(G, NumAreas, AreaCells);
		R.Stats.Areas = NumAreas;
		TArray<int32> AreaFirst; AreaFirst.Init(-1, NumAreas);
		for (int32 I = 0; I < N; ++I) if (Area[I] >= 0 && AreaFirst[Area[I]] < 0) AreaFirst[Area[I]] = I;

		TArray<FCenter> Centers = FClusterGenerator::Centers(G, Pr, Area, AreaCells);
		R.Stats.Centers = Centers.Num();
		TArray<int32> Label = FClusterGenerator::Grow(G, Pr, Centers);
		R.Stats.MergedClusters = FClusterGenerator::MergeSmall(G, Pr, Label, Centers.Num());

		FAlleyNetworkBuilder Alleys;
		Alleys.Build(G, Pr, Label, R.Stats);

		// Blocks: free, labelled, not alley. The largest 4-connected piece of each label is the block.
		TArray<uint8> BlockMask; BlockMask.Init(0, N);
		for (int32 I = 0; I < N; ++I) BlockMask[I] = G.Kind[I] == Free && Label[I] >= 0 && !Alleys.IsAlley[I];
		TArray<int32> Piece; Piece.Init(-1, N);
		TArray<int32> PieceLabel, PieceCells;
		TArray<int32> Stack;
		for (int32 I = 0; I < N; ++I)
		{
			if (!BlockMask[I] || Piece[I] >= 0) continue;
			const int32 Id = PieceLabel.Num();
			PieceLabel.Add(Label[I]); PieceCells.Add(0);
			Stack.Reset(); Stack.Add(I); Piece[I] = Id;
			while (Stack.Num())
			{
				const int32 C = Stack.Pop(EAllowShrinking::No); ++PieceCells[Id];
				const int32 X = C % G.W, Y = C / G.W;
				for (const FIntPoint& D : N4)
				{
					const int32 NX = X + D.X, NY = Y + D.Y;
					if (!G.InRange(NX, NY)) continue;
					const int32 NI = G.Index(NX, NY);
					if (BlockMask[NI] && Piece[NI] < 0 && Label[NI] == Label[I]) { Piece[NI] = Id; Stack.Add(NI); }
				}
			}
		}
		TArray<int32> BestPiece; BestPiece.Init(-1, Centers.Num());
		for (int32 P = 0; P < PieceLabel.Num(); ++P)
		{
			int32& B = BestPiece[PieceLabel[P]];
			if (B < 0 || PieceCells[P] > PieceCells[B]) B = P;
		}
		// Keep only the chosen piece of each label in the mask (other fragments become vacant land).
		for (int32 I = 0; I < N; ++I)
			if (BlockMask[I] && BestPiece[PieceLabel[Piece[I]]] != Piece[I]) BlockMask[I] = 0;
		const TArray<float> Inscribed = DistanceInside(G, BlockMask);

		// Per piece: bounds, centroid, inscribed radius, access.
		struct FAcc { int32 X0 = INT32_MAX, Y0 = INT32_MAX, X1 = -1, Y1 = -1; FVector2D Sum = FVector2D::ZeroVector; float MaxIn = 0.f; bool bAccess = false; };
		TArray<FAcc> Acc; Acc.SetNum(PieceLabel.Num());
		for (int32 I = 0; I < N; ++I)
		{
			if (!BlockMask[I]) continue;
			FAcc& A = Acc[Piece[I]];
			const int32 X = I % G.W, Y = I / G.W;
			A.X0 = FMath::Min(A.X0, X); A.Y0 = FMath::Min(A.Y0, Y); A.X1 = FMath::Max(A.X1, X); A.Y1 = FMath::Max(A.Y1, Y);
			A.Sum += G.CellCenter(X, Y);
			A.MaxIn = FMath::Max(A.MaxIn, Inscribed[I]);
			if (!A.bAccess)
			{
				for (const FIntPoint& D : N8)
				{
					const int32 NX = X + D.X, NY = Y + D.Y;
					if (!G.InRange(NX, NY)) continue;
					const int32 NI = G.Index(NX, NY);
					if (G.Kind[NI] == Road || (Alleys.IsAlley[NI] && (Alleys.ComponentRoad[Alleys.Component[NI]] || (Pr.AccessMode == 1 && Alleys.ComponentEdge[Alleys.Component[NI]])))) { A.bAccess = true; break; }
				}
			}
		}
		const double CellArea = G.Cell * G.Cell;
		TArray<int32> BlockPiece;
		for (int32 L = 0; L < Centers.Num(); ++L)
		{
			const int32 P = BestPiece[L];
			if (P < 0) continue;
			const FAcc& A = Acc[P];
			const double AreaCm2 = PieceCells[P] * CellArea;
			const double InR = A.MaxIn * G.Cell;
			if (AreaCm2 < Pr.MinimumBlockArea || InR * 2.0 < Pr.MinimumBlockWidth)
			{
				R.DroppedCenters.Add(Centers[L].P);
				++R.Stats.DroppedBlocks;
				continue;
			}
			FBlock B;
			B.ClusterId = Centers[L].ClusterId;
			B.Center = Centers[L].P;
			B.Centroid = A.Sum / PieceCells[P];
			B.AreaCm2 = AreaCm2;
			B.InscribedRadius = InR;
			B.bAccessible = A.bAccess;
			{
				// Stable area id: hash of the area's first cell in world coordinates.
				const int32 First = AreaFirst[Area[Centers[L].Cell]];
				B.AreaId = (int32)(HashCell(Pr.Seed, G.OX + First % G.W, G.OY + First / G.W, 31) & 0x7FFFFFFF);
			}
			TArray<TArray<FIntPoint>> Loops = TraceLoops(A.X0 - 1, A.Y0 - 1, A.X1 + 1, A.Y1 + 1,
				[&](int32 X, int32 Y) { return G.InRange(X, Y) && BlockMask[G.Index(X, Y)] && Piece[G.Index(X, Y)] == P; });
			int32 Outer = -1; double OuterA = 0;
			for (int32 k = 0; k < Loops.Num(); ++k) { const double LA = LoopArea(Loops[k]); if (LA > OuterA) { OuterA = LA; Outer = k; } }
			if (Outer >= 0) B.Outline = Simplify(G, Loops[Outer], 1.2);
			R.Stats.InaccessibleBlocks += !B.bAccessible;
			R.Blocks.Add(MoveTemp(B));
			BlockPiece.Add(P);
		}
		R.Stats.Blocks = R.Blocks.Num();

		if (Pr.bPlaceHouses && In.HouseTypes.Num())
		{
			const double TH = FPlatformTime::Seconds();
			FHousePlacementSolver Solver(G, Pr, In, BlockMask, Piece, Inscribed, Alleys);
			for (int32 b = 0; b < R.Blocks.Num(); ++b)
			{
				if (!R.Blocks[b].bAccessible) continue;
				Solver.PlaceBlock(R.Blocks[b], BlockPiece[b], R);
			}
			R.Stats.HouseMilliseconds = (FPlatformTime::Seconds() - TH) * 1000.0;
		}

		// Trace exact shared cell edges before thinning the debug view.
        if (Pr.bGenerateAreaInfrastructure)
        {
            TMap<FIntPoint,TArray<FIntPoint>> Neighbours;
            TArray<FIntPoint> Order;
            auto AddEdge = [&](FIntPoint A, FIntPoint B)
            {
                if (!Neighbours.Contains(A)) Order.Add(A);
                Neighbours.FindOrAdd(A).Add(B);
                if (!Neighbours.Contains(B)) Order.Add(B);
                Neighbours.FindOrAdd(B).Add(A);
            };
            for (int32 I=0; I<N; ++I)
            {
                if (!Alleys.IsInterface[I] || Alleys.Component[I]<0) continue;
                const int32 Network=Alleys.Component[I];
                if (!Alleys.ComponentRoad[Network] && !(Pr.AccessMode==1 && Alleys.ComponentEdge[Network])) continue;
                const int32 X=I%G.W, Y=I/G.W;
                for (FIntPoint D : N4)
                {
                    const int32 NX=X+D.X, NY=Y+D.Y;
                    const int32 J=G.InRange(NX,NY)?G.Index(NX,NY):INDEX_NONE;
                    if (J==INDEX_NONE || G.Kind[J]==Outside) { if (Pr.EdgeAlley<=0) continue; }
                    else if (G.Kind[J]!=Free || Label[J]==Label[I] || J<I) continue;
                    const FIntPoint A(X+(D.X>0),Y+(D.Y>0));
                    AddEdge(A,A+FIntPoint(D.X==0,D.Y==0));
                }
            }
            TSet<TPair<FIntPoint,FIntPoint>> Used;
            auto Trace = [&](FIntPoint Start,FIntPoint Next)
            {
                TArray<FVector2D> Path{G.Corner(Start.X,Start.Y)};
                FIntPoint From=Start;
                while (!Used.Contains({From,Next}))
                {
                    Used.Add({From,Next}); Used.Add({Next,From});
                    const FVector2D P=G.Corner(Next.X,Next.Y);
                    if (Path.Num()>1 && FVector2D::CrossProduct(Path.Last()-Path[Path.Num()-2],P-Path.Last())==0) Path.Pop();
                    Path.Add(P);
                    const auto& Adj=Neighbours[Next];
                    if (Next==Start || Adj.Num()!=2) break;
                    const FIntPoint To=Adj[0]==From?Adj[1]:Adj[0];
                    From=Next; Next=To;
                }
                if (Path.Num()>1) R.AlleyPaths.Add(MoveTemp(Path));
            };
            for (int32 Pass=0; Pass<2; ++Pass)
                for (FIntPoint V : Order)
                    if (Pass==1 || Neighbours[V].Num()!=2)
                        for (FIntPoint W : Neighbours[V]) if (!Used.Contains({V,W})) Trace(V,W);
        }
        // Alley centre cells (thinned on a world-anchored 2 m lattice; junctions always kept).
		for (int32 I = 0; I < N; ++I)
		{
			if (!Alleys.IsInterface[I]) continue;
			const int32 X = I % G.W, Y = I / G.W;
			TSet<int32> Around;
			for (int32 DY = -1; DY <= 1; ++DY)
				for (int32 DX = -1; DX <= 1; ++DX)
					if (G.InRange(X + DX, Y + DY) && Label[G.Index(X + DX, Y + DY)] >= 0) Around.Add(Label[G.Index(X + DX, Y + DY)]);
			const bool bJunction = Around.Num() >= 3;
			if (!bJunction && ((G.OX + X) % 2 != 0 || (G.OY + Y) % 2 != 0)) continue;
			FAlleyCell AC;
			AC.Position = G.CellCenter(X, Y);
			AC.AlleyId = Alleys.Component[I];
			AC.bRoadConnected = AC.AlleyId >= 0 && Alleys.ComponentRoad[AC.AlleyId];
			AC.bJunction = bJunction;
			R.AlleyCenters.Add(AC);
		}

		if (bWantMaskOutlines)
		{
			auto Outlines = [&](TFunctionRef<bool(uint8)> Pred, TArray<FPolygon2>& Out)
			{
				for (const TArray<FIntPoint>& L : TraceLoops(0, 0, G.W - 1, G.H - 1, [&](int32 X, int32 Y) { return G.InRange(X, Y) && Pred(G.Kind[G.Index(X, Y)]); }))
				{
					Out.Add(Simplify(G, L, 0.9));
				}
			};
			Outlines([](uint8 K) { return K == Road; }, R.RoadMaskOutlines);
			Outlines([](uint8 K) { return K == Detail; }, R.DetailMaskOutlines);
			Outlines([](uint8 K) { return K == Occupied; }, R.OccupiedMaskOutlines);
			Outlines([](uint8 K) { return K == Free; }, R.UsableOutlines);
		}
		R.Stats.Milliseconds = (FPlatformTime::Seconds() - T0) * 1000.0;
		return R;
	}
}
