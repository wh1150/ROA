#include "Map/TerSlumRoadGround.h"

#if WITH_EDITOR
#include "Data/PCGPolyLineData.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeLayerInfoObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"

namespace TerSlumRoadGround
{
	static const FName LayerNames[4] = {TEXT("Asphalt"), TEXT("Soil"), TEXT("SoilPuddle"), TEXT("AsphaltPuddle")};

	struct FStamp
	{
		int32 U = 0, V = 0;
		float Cell = 25;
		TArray<float> Height;      // cm, U*V, u fastest
		TArray<uint8> Weights[4];  // per layer
		FDateTime Stamp;
		FString Path;

		bool Load(const FString& InPath)
		{
			const FDateTime Time = IFileManager::Get().GetTimeStamp(*InPath);
			if (Path == InPath && Time == Stamp && Height.Num()) { return true; }
			TArray<uint8> Bytes;
			if (!FFileHelper::LoadFileToArray(Bytes, *InPath)) { return false; }
			FMemoryReader Ar(Bytes);
			int32 Magic = 0;
			Ar << Magic << U << V << Cell;
			if (Magic != 0x53525331 || U <= 1 || V <= 1) { return false; }
			Height.SetNumUninitialized(U * V);
			Ar.Serialize(Height.GetData(), Height.Num() * sizeof(float));
			for (TArray<uint8>& W : Weights) { W.SetNumUninitialized(U * V); Ar.Serialize(W.GetData(), W.Num()); }
			Path = InPath; Stamp = Time;
			return !Ar.IsError();
		}

		// Bilinear sample at stamp coords (u along, v across), u clamped.
		void Sample(double Uf, double Vf, float& OutH, float OutW[4]) const
		{
			Uf = FMath::Clamp(Uf, 0.0, U - 1.0); Vf = FMath::Clamp(Vf, 0.0, V - 1.0);
			const int32 U0 = FMath::FloorToInt(Uf), V0 = FMath::FloorToInt(Vf);
			const int32 U1 = FMath::Min(U0 + 1, U - 1), V1 = FMath::Min(V0 + 1, V - 1);
			const float A = Uf - U0, B = Vf - V0;
			auto Lerp4 = [&](auto&& Get) { return FMath::BiLerp<float>(Get(U0, V0), Get(U1, V0), Get(U0, V1), Get(U1, V1), A, B); };
			OutH = Lerp4([&](int32 X, int32 Y) { return Height[Y * U + X]; });
			for (int32 L = 0; L < 4; ++L) { OutW[L] = Lerp4([&](int32 X, int32 Y) { return float(Weights[L][Y * U + X]); }); }
		}

		// Sample along an infinite repetition with a crossfade over SeamCells at each seam.
		void SampleRepeating(double Ucells, double Vf, double SeamCells, float& OutH, float OutW[4]) const
		{
			const double Len = U - 1;
			double T = FMath::Fmod(Ucells, Len); if (T < 0) { T += Len; }
			Sample(T, Vf, OutH, OutW);
			if (T < SeamCells && SeamCells > 0)
			{
				float H2, W2[4];
				Sample(Len - SeamCells + T, Vf, H2, W2);
				const float K = T / SeamCells;
				OutH = FMath::Lerp(H2, OutH, K);
				for (int32 L = 0; L < 4; ++L) { OutW[L] = FMath::Lerp(W2[L], OutW[L], K); }
			}
		}
	};

	FString Apply(UWorld* World, const TArray<const UPCGPolyLineData*>& Lines, const FTerSlumRoadGroundOptions& O)
	{
		static FStamp Stamp;
		if (!World || Lines.Num() == 0) { return TEXT("road: no world/line"); }
		if (!Stamp.Load(O.StampFile)) { return TEXT("road: stamp load failed"); }

		ALandscape* Landscape = nullptr;
		for (TActorIterator<ALandscape> It(World); It; ++It)
		{
			if (It->GetActorLabel() == O.LandscapeLabel && !It->IsTemporarilyHiddenInEditor() && !It->IsHidden() && It->GetLandscapeInfo()) { Landscape = *It; break; }
		}
		if (!Landscape) { return TEXT("road: landscape not found"); }
		ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
		int32 MinX, MinY, MaxX, MaxY;
		if (!Info->GetLandscapeExtent(MinX, MinY, MaxX, MaxY)) { return TEXT("road: no extent"); }

		// Corridor edit layer, Asphalt subtractive so the layer can lower it to the stamp value exactly.
		const FName EditLayerName(*FString::Printf(TEXT("SlumRoad_%s"), *O.OwnerName));
		int32 LayerIndex = Landscape->GetLayerIndex(EditLayerName);
		if (LayerIndex == INDEX_NONE) { LayerIndex = Landscape->CreateLayer(EditLayerName); }
		ULandscapeEditLayerBase* EditLayer = Landscape->GetEditLayer(LayerIndex);
		if (!EditLayer) { return TEXT("road: edit layer failed"); }
		ULandscapeLayerInfoObject* Infos[4] = {};
		for (int32 L = 0; L < 4; ++L)
		{
			if (const FLandscapeTargetLayerSettings* S = Landscape->GetTargetLayers().Find(LayerNames[L])) { Infos[L] = S->LayerInfoObj; }
		}
		if (!Infos[0]) { return TEXT("road: Asphalt layer missing"); }
		TMap<TObjectPtr<ULandscapeLayerInfoObject>, bool> Blend;
		for (int32 L = 0; L < 4; ++L) { if (Infos[L]) { Blend.Add(Infos[L], L == 0); } }
		EditLayer->SetWeightmapLayerAllocationBlend(Blend, true);
		const FGuid LayerGuid = EditLayer->GetGuid();
		Landscape->ClearLayer(LayerGuid);

		// Dense samples along every line: position, distance, line index.
		struct FSample { FVector2D P; double S; int32 Line; double K = 1; };
		TArray<FSample> Samples;
		TArray<double> Lengths;
		const double Step = 25;
		for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
		{
			const UPCGPolyLineData* Line = Lines[LineIndex];
			const double Length = Line ? Line->GetLength() : 0;
			Lengths.Add(Length);
			if (Length < 100) { continue; }
			for (double D = 0; D <= Length; D += Step)
			{
				double Remaining = D;
				for (int32 Seg = 0; Seg < Line->GetNumSegments(); ++Seg)
				{
					const double SegLen = Line->GetSegmentLength(Seg);
					if (Remaining <= SegLen || Seg == Line->GetNumSegments() - 1)
					{
						Samples.Add({FVector2D(Line->GetLocationAtDistance(Seg, FMath::Min(Remaining, SegLen))), D, LineIndex});
						break;
					}
					Remaining -= SegLen;
				}
			}
		}
		if (Samples.Num() < 2) { return TEXT("road: lines too short"); }

		// Per-sample groove width multiplier (road width volumes); the stamp is stretched across, not along.
		double MaxK = 1;
		if (O.WidthScale)
		{
			for (FSample& X : Samples) { X.K = FMath::Max(0.05, O.WidthScale(X.P)); MaxK = FMath::Max(MaxK, X.K); }
		}
		const double HalfW = (Stamp.V - 1) * 0.5 * Stamp.Cell;
		FBox2D Bounds(ForceInit);
		for (const FSample& X : Samples) { Bounds += X.P; }
		Bounds = Bounds.ExpandBy(HalfW * MaxK + 100);

		const double CellSize = 400;
		// Neighbor cells searched per vertex; grows with the widest groove (2 at the stamp's own width).
		const int32 Reach = FMath::Max(2, FMath::CeilToInt(2 * MaxK));
		TMap<FIntPoint, TArray<int32>> Grid;
		for (int32 I = 0; I < Samples.Num(); ++I) { Grid.FindOrAdd(FIntPoint(FMath::FloorToInt(Samples[I].P.X / CellSize), FMath::FloorToInt(Samples[I].P.Y / CellSize))).Add(I); }

		const FTransform T = Landscape->GetActorTransform();
		int32 X1 = MaxX, Y1 = MaxY, X2 = MinX, Y2 = MinY;
		for (const FVector2D& C : {Bounds.Min, Bounds.Max, FVector2D(Bounds.Min.X, Bounds.Max.Y), FVector2D(Bounds.Max.X, Bounds.Min.Y)})
		{
			const FVector L = T.InverseTransformPosition(FVector(C, 0));
			X1 = FMath::Min(X1, FMath::FloorToInt(L.X)); Y1 = FMath::Min(Y1, FMath::FloorToInt(L.Y));
			X2 = FMath::Max(X2, FMath::CeilToInt(L.X)); Y2 = FMath::Max(Y2, FMath::CeilToInt(L.Y));
		}
		X1 = FMath::Max(X1, MinX); Y1 = FMath::Max(Y1, MinY); X2 = FMath::Min(X2, MaxX); Y2 = FMath::Min(Y2, MaxY);
		if (X1 >= X2 || Y1 >= Y2) { return TEXT("road: outside landscape"); }
		const int32 W = X2 - X1 + 1, H = Y2 - Y1 + 1;

		TArray<uint16> Heights; Heights.Init(32768, W * H);
		TArray<uint8> Weights[4];
		for (TArray<uint8>& Arr : Weights) { Arr.Init(0, W * H); }
		const double RawPerCm = 128.0 / T.GetScale3D().Z;
		const double SeamCells = O.SeamFade / Stamp.Cell;
		int64 Touched = 0; float MinCm = 0;
		TArray<int32> BestPerLine; TArray<double> BestD;

		for (int32 Y = 0; Y < H; ++Y)
		{
			for (int32 X = 0; X < W; ++X)
			{
				const FVector2D Wp(T.TransformPosition(FVector(X1 + X, Y1 + Y, 0)));
				const FIntPoint C(FMath::FloorToInt(Wp.X / CellSize), FMath::FloorToInt(Wp.Y / CellSize));
				BestPerLine.Init(INDEX_NONE, Lines.Num());
				BestD.Init(TNumericLimits<double>::Max(), Lines.Num());
				bool bNear = false;
				for (int32 DY = -Reach; DY <= Reach; ++DY)
				{
					for (int32 DX = -Reach; DX <= Reach; ++DX)
					{
						if (const TArray<int32>* Cell = Grid.Find(C + FIntPoint(DX, DY)))
						{
							bNear = true;
							for (int32 I : *Cell)
							{
								const double D = FVector2D::DistSquared(Wp, Samples[I].P);
								if (D < BestD[Samples[I].Line]) { BestD[Samples[I].Line] = D; BestPerLine[Samples[I].Line] = I; }
							}
						}
					}
				}
				if (!bNear) { continue; }
				bool bAny = false; float Hcm = 0; float Target[4] = {255.f, 0, 0, 0};
				for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
				{
					const int32 Best = BestPerLine[LineIndex];
					if (Best == INDEX_NONE || BestD[LineIndex] > FMath::Square(HalfW * Samples[Best].K + 50)) { continue; }
					const double K = Samples[Best].K, LineHalfW = HalfW * K;
					const int32 Prev = (Best > 0 && Samples[Best - 1].Line == LineIndex) ? Best - 1 : Best;
					const int32 Next = (Best + 1 < Samples.Num() && Samples[Best + 1].Line == LineIndex) ? Best + 1 : Best;
					const FVector2D Tan = (Samples[Next].P - Samples[Prev].P).GetSafeNormal();
					const FVector2D Rel = Wp - Samples[Best].P;
					const double Length = Lengths[LineIndex];
					const double Along = Samples[Best].S + (Rel | Tan);
					const double Across = Tan.X * Rel.Y - Tan.Y * Rel.X;
					if (FMath::Abs(Across) > LineHalfW || Along < 0 || Along > Length) { continue; }
					const double EdgeK = FMath::Clamp((LineHalfW - FMath::Abs(Across)) / FMath::Max(O.EdgeFade, 1.0), 0.0, 1.0);
					const double EndK = FMath::Clamp(FMath::Min(Along, Length - Along) / FMath::Max(O.EndFade, 1.0), 0.0, 1.0);
					const float Fade = FMath::SmoothStep(0.f, 1.f, float(EdgeK * EndK));
					float H1, Wt[4];
					const double Start = (O.StartOffset + LineIndex * 3700.0) / Stamp.Cell;
					Stamp.SampleRepeating(Start + Along / Stamp.Cell, Across / K / Stamp.Cell + (Stamp.V - 1) * 0.5, SeamCells, H1, Wt);
					H1 *= O.DepthScale * Fade;
					// Junctions: deepest groove wins, otherwise the higher berm; paint keeps the strongest road look.
					Hcm = !bAny ? H1 : ((H1 < 0 || Hcm < 0) ? FMath::Min(Hcm, H1) : FMath::Max(Hcm, H1));
					Target[0] = FMath::Min(Target[0], FMath::Lerp(255.f, Wt[0], Fade));
					for (int32 L = 1; L < 4; ++L) { Target[L] = FMath::Max(Target[L], Wt[L] * Fade); }
					bAny = true;
				}
				if (!bAny) { continue; }
				MinCm = FMath::Min(MinCm, Hcm);
				const int32 Index = Y * W + X;
				Heights[Index] = (uint16)FMath::Clamp(FMath::RoundToInt(32768.0 + Hcm * RawPerCm), 0, 65535);
				Weights[0][Index] = (uint8)FMath::Clamp(FMath::RoundToInt(255.f - Target[0]), 0, 255); // subtractive
				for (int32 L = 1; L < 4; ++L) { Weights[L][Index] = (uint8)FMath::Clamp(FMath::RoundToInt(Target[L]), 0, 255); }
				++Touched;
			}
		}

		{
			FScopedSetLandscapeEditingLayer Scope(Landscape, LayerGuid, [Landscape] { Landscape->RequestLayersContentUpdateForceAll(); });
			FLandscapeEditDataInterface Edit(Info);
			Edit.SetHeightData(X1, Y1, X2, Y2, Heights.GetData(), 0, true);
			for (int32 L = 0; L < 4; ++L)
			{
				if (Infos[L]) { Edit.SetAlphaData(Infos[L], X1, Y1, X2, Y2, Weights[L].GetData(), 0, ELandscapeLayerPaintingRestriction::None, false, false); }
			}
		}
		return FString::Printf(TEXT("road: layer=%s lines=%d rect=%dx%d touched=%lld minCm=%.1f"), *EditLayerName.ToString(), Lines.Num(), W, H, Touched, MinCm);
	}
}
#endif
