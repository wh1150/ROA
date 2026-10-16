#include "VFX/TerFluidInteractionProfile.h"
#include "Curves/CurveFloat.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#if WITH_EDITOR
#include "StaticMeshResources.h"
#endif

float UTerFluidInteractionProfile::GetExpansion(float Alpha) const { return EvaluateCurve(ExpansionCurve, Alpha); }
float UTerFluidInteractionProfile::GetRecovery(float Alpha) const { return EvaluateCurve(RecoveryCurve, Alpha); }

float UTerFluidInteractionProfile::SampleShape(FVector2D Point) const
{
	if (Shape != ETerFluidShape::MeshFootprint)
	{
		return Point.SizeSquared() <= 1.f && (Shape != ETerFluidShape::Semicircle || Point.X >= 0.f) ? 1.f : 0.f;
	}
	if (BakedMesh != InteractionMesh || FootprintPixels.Num() != FootprintSize * FootprintSize || FMath::Abs(Point.X) > 1 || FMath::Abs(Point.Y) > 1) { return 0; }
	const int32 X = FMath::Clamp(FMath::FloorToInt((Point.X * .5f + .5f) * FootprintSize), 0, FootprintSize - 1);
	const int32 Y = FMath::Clamp(FMath::FloorToInt((Point.Y * .5f + .5f) * FootprintSize), 0, FootprintSize - 1);
	return FootprintPixels[Y * FootprintSize + X] / 255.f;
}

bool UTerFluidInteractionProfile::BakeMeshFootprint()
{
#if WITH_EDITOR
	if (!InteractionMesh || !InteractionMesh->GetRenderData() || InteractionMesh->GetRenderData()->LODResources.IsEmpty()) { return false; }
	const FStaticMeshLODResources& LOD = InteractionMesh->GetRenderData()->LODResources[0];
	const auto& Positions = LOD.VertexBuffers.PositionVertexBuffer;
	float Extent = 0;
	for (uint32 I = 0; I < Positions.GetNumVertices(); ++I)
	{
		const FVector3f P = Positions.VertexPosition(I);
		Extent = FMath::Max(Extent, FMath::Max(FMath::Abs(P.X), FMath::Abs(P.Y)));
	}
	if (Extent < UE_SMALL_NUMBER) { return false; }
	TArray<uint8> Pixels;
	Pixels.Init(0, FootprintSize * FootprintSize);
	const auto Indices = LOD.IndexBuffer.GetArrayView();
	for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
	{
		FVector2D P[3];
		for (int32 J = 0; J < 3; ++J)
		{
			const FVector3f V = Positions.VertexPosition(Indices[I + J]);
			P[J] = (FVector2D(V.X, V.Y) / Extent * .5 + FVector2D(.5, .5)) * FootprintSize;
		}
		const int32 MinX = FMath::Clamp(FMath::FloorToInt(FMath::Min3(P[0].X, P[1].X, P[2].X)), 0, FootprintSize - 1);
		const int32 MaxX = FMath::Clamp(FMath::CeilToInt(FMath::Max3(P[0].X, P[1].X, P[2].X)), 0, FootprintSize - 1);
		const int32 MinY = FMath::Clamp(FMath::FloorToInt(FMath::Min3(P[0].Y, P[1].Y, P[2].Y)), 0, FootprintSize - 1);
		const int32 MaxY = FMath::Clamp(FMath::CeilToInt(FMath::Max3(P[0].Y, P[1].Y, P[2].Y)), 0, FootprintSize - 1);
		const auto Cross = [](FVector2D A, FVector2D B) { return A.X * B.Y - A.Y * B.X; };
		if (FMath::Abs(Cross(P[1] - P[0], P[2] - P[0])) < UE_SMALL_NUMBER) { continue; }
		for (int32 Y = MinY; Y <= MaxY; ++Y) for (int32 X = MinX; X <= MaxX; ++X)
		{
			const FVector2D Q(X + .5, Y + .5);
			const double A = Cross(P[1] - P[0], Q - P[0]), B = Cross(P[2] - P[1], Q - P[1]), C = Cross(P[0] - P[2], Q - P[2]);
			if ((A >= 0 && B >= 0 && C >= 0) || (A <= 0 && B <= 0 && C <= 0)) { Pixels[Y * FootprintSize + X] = 255; }
		}
	}
	if (!Pixels.Contains(255)) { return false; }
	Modify();
	FootprintPixels = MoveTemp(Pixels);
	BakedMesh = InteractionMesh;
	if (!MeshFootprint) { MeshFootprint = NewObject<UTexture2D>(this, TEXT("BakedFootprint"), RF_Public); }
	MeshFootprint->Source.Init(FootprintSize, FootprintSize, 1, 1, TSF_G8, FootprintPixels.GetData());
	MeshFootprint->SRGB = false;
	MeshFootprint->CompressionSettings = TC_Grayscale;
	MeshFootprint->MipGenSettings = TMGS_NoMipmaps;
	MeshFootprint->AddressX = TA_Clamp;
	MeshFootprint->AddressY = TA_Clamp;
	MeshFootprint->PostEditChange();
	MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

float UTerFluidInteractionProfile::EvaluateCurve(const UCurveFloat* Curve, float Alpha)
{
	Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
	if (Alpha == 0.f || Alpha == 1.f) { return Alpha; }
	return Curve ? FMath::Clamp(Curve->GetFloatValue(Alpha), 0.f, 1.f)
		: 1.f - FMath::Square(1.f - Alpha);
}
