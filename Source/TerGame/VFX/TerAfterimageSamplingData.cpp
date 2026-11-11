#include "VFX/TerAfterimageSamplingData.h"

#include "Engine/Texture2D.h"

#if WITH_EDITOR
#include "DynamicMesh/DynamicMesh3.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSampling.h"
#include "Engine/StaticMesh.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Sampling/MeshSurfacePointSampling.h"
#include "StaticMeshResources.h"

namespace TerAfterimageSampling
{
	bool ReadMesh(UObject* Source, int32 LODIndex, FName RegionName,
		TArray<FVector3d>& Positions, TArray<uint32>& Indices, TArray<int32>& TriangleOffsets, FString& Error)
	{
		if (USkeletalMesh* SkeletalMesh = Cast<USkeletalMesh>(Source))
		{
			if (SkeletalMesh->IsCompiling())
			{
				Error = TEXT("Wait for the Skeletal Mesh to finish loading before baking.");
				return false;
			}
			const FSkeletalMeshRenderData* RenderData = SkeletalMesh->GetResourceForRendering();
			if (!RenderData || !RenderData->LODRenderData.IsValidIndex(LODIndex))
			{
				Error = TEXT("Skeletal Mesh LOD render data is unavailable.");
				return false;
			}
			const FSkeletalMeshLODRenderData& LOD = RenderData->LODRenderData[LODIndex];
			const FPositionVertexBuffer& Vertices = LOD.StaticVertexBuffers.PositionVertexBuffer;
			for (uint32 Index = 0; Index < Vertices.GetNumVertices(); ++Index)
			{
				Positions.Add(FVector3d(Vertices.VertexPosition(Index)));
			}
			LOD.MultiSizeIndexContainer.GetIndexBuffer(Indices);
			if (!RegionName.IsNone())
			{
				const FSkeletalMeshSamplingInfo& Sampling = SkeletalMesh->GetSamplingInfo();
				const int32 RegionIndex = Sampling.IndexOfRegion(RegionName);
				if (RegionIndex == INDEX_NONE || Sampling.GetRegion(RegionIndex).LODIndex != LODIndex
					|| !Sampling.GetBuiltData().RegionBuiltData.IsValidIndex(RegionIndex))
				{
					Error = TEXT("Sampling Region is missing or uses a different LOD.");
					return false;
				}
				// Sampling regions contain index-buffer offsets, not triangle numbers.
				TriangleOffsets = Sampling.GetRegionBuiltData(RegionIndex).TriangleIndices;
				if (TriangleOffsets.IsEmpty())
				{
					Error = TEXT("Sampling Region contains no triangles. Check the mesh's sampling settings.");
					return false;
				}
				return true;
			}
		}
		else if (UStaticMesh* StaticMesh = Cast<UStaticMesh>(Source))
		{
			if (StaticMesh->IsCompiling())
			{
				Error = TEXT("Wait for the Static Mesh to finish loading before baking.");
				return false;
			}
			const FStaticMeshRenderData* RenderData = StaticMesh->GetRenderData();
			if (!RenderData || !RenderData->LODResources.IsValidIndex(LODIndex))
			{
				Error = TEXT("Static Mesh LOD render data is unavailable.");
				return false;
			}
			const FStaticMeshLODResources& LOD = RenderData->LODResources[LODIndex];
			const FPositionVertexBuffer& Vertices = LOD.VertexBuffers.PositionVertexBuffer;
			for (uint32 Index = 0; Index < Vertices.GetNumVertices(); ++Index)
			{
				Positions.Add(FVector3d(Vertices.VertexPosition(Index)));
			}
			const FIndexArrayView IndexView = LOD.IndexBuffer.GetArrayView();
			for (int32 Index = 0; Index < IndexView.Num(); ++Index)
			{
				Indices.Add(IndexView[Index]);
			}
		}
		else
		{
			Error = TEXT("Select a Skeletal Mesh or Static Mesh asset.");
			return false;
		}

		for (int32 Offset = 0; Offset + 2 < Indices.Num(); Offset += 3)
		{
			TriangleOffsets.Add(Offset);
		}
		return true;
	}
}
#endif

bool UTerAfterimageSamplingData::IsCompatible(const UObject* Mesh, int32 MeshLOD) const
{
	return Mesh && SourceMesh == Mesh && BakedMesh == Mesh && MeshLOD == BakedLODIndex && LODIndex == BakedLODIndex
		&& MinimumDistance == BakedMinimumDistance && SamplingRegion == BakedSamplingRegion
		&& SampleTexture && SampleCount > 0
		&& int64(SampleCount) <= int64(SampleTexture->GetSizeX()) * SampleTexture->GetSizeY();
}

void UTerAfterimageSamplingData::Bake()
{
#if WITH_EDITOR
	Modify();
	if (!FMath::IsFinite(MinimumDistance) || MinimumDistance < 0.5f || LODIndex < 0)
	{
		BakeStatus = TEXT("Minimum Distance must be at least 0.5 cm; LOD must be non-negative.");
		return;
	}
	TArray<FVector3d> Positions;
	TArray<uint32> Indices;
	TArray<int32> TriangleOffsets;
	if (!TerAfterimageSampling::ReadMesh(SourceMesh, LODIndex, SamplingRegion, Positions, Indices, TriangleOffsets, BakeStatus))
	{
		return;
	}

	UE::Geometry::FDynamicMesh3 Surface;
	TArray<int32> RenderTriangleIDs;
	for (const int32 Offset : TriangleOffsets)
	{
		if (Offset < 0 || Offset % 3 != 0 || Offset + 2 >= Indices.Num())
		{
			BakeStatus = TEXT("Invalid triangle offset in the source mesh.");
			return;
		}
		UE::Geometry::FIndex3i Vertices;
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			if (!Positions.IsValidIndex(Indices[Offset + Corner]))
			{
				BakeStatus = TEXT("Invalid vertex index in the source mesh.");
				return;
			}
			// Disconnected triangles preserve render-index correspondence across UV seams/non-manifold meshes.
			Vertices[Corner] = Surface.AppendVertex(Positions[Indices[Offset + Corner]]);
		}
		Surface.AppendTriangle(Vertices);
		RenderTriangleIDs.Add(Offset / 3);
	}

	UE::Geometry::FMeshSurfacePointSampling Sampler;
	Sampler.SampleRadius = MinimumDistance * 0.5;
	Sampler.bComputeBarycentrics = true;
	Sampler.RandomSeed = 0;
	Sampler.MaxSubSamplePoints = 1000000;
	// Zero requests maximal sampling; the default uint32 limit overflows the sampler's int32 argument.
	Sampler.MaxSamples = 0;
	Sampler.ComputePoissonSampling(Surface);
	const int32 Count = Sampler.Samples.Num();
	if (Count <= 0 || Count > 65536 || Sampler.BarycentricCoords.Num() != Count || Sampler.TriangleIDs.Num() != Count)
	{
		BakeStatus = TEXT("Bake produced no usable samples or exceeded 65,536 samples. Increase Minimum Distance if necessary.");
		return;
	}

	const int32 Width = FMath::RoundUpToPowerOfTwo(FMath::CeilToInt(FMath::Sqrt(float(Count))));
	const int32 Height = FMath::DivideAndRoundUp(Count, Width);
	TArray<FVector4f> Texels;
	Texels.Init(FVector4f(-1, 0, 0, 0), Width * Height);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector3d& Barycentric = Sampler.BarycentricCoords[Index];
		Texels[Index] = FVector4f(float(RenderTriangleIDs[Sampler.TriangleIDs[Index]]),
			float(Barycentric.X), float(Barycentric.Y), float(Barycentric.Z));
	}
	if (!SampleTexture)
	{
		SampleTexture = NewObject<UTexture2D>(this, TEXT("SurfaceSamples"), RF_Public | RF_Transactional);
	}
	SampleTexture->Modify();
	SampleTexture->Source.Init(Width, Height, 1, 1, TSF_RGBA32F, reinterpret_cast<const uint8*>(Texels.GetData()));
	SampleTexture->SRGB = false;
	SampleTexture->CompressionSettings = TC_HDR_F32;
	SampleTexture->MipGenSettings = TMGS_NoMipmaps;
	SampleTexture->Filter = TF_Nearest;
	SampleTexture->AddressX = TA_Clamp;
	SampleTexture->AddressY = TA_Clamp;
	SampleTexture->NeverStream = true;
	SampleTexture->PostEditChange();
	SampleCount = Count;
	BakedMesh = SourceMesh;
	BakedLODIndex = LODIndex;
	BakedMinimumDistance = MinimumDistance;
	BakedSamplingRegion = SamplingRegion;
	BakeStatus = FString::Printf(TEXT("Baked %d samples, %.2f cm minimum spacing, LOD %d. Save this asset; rebake after mesh topology changes."),
		Count, MinimumDistance, LODIndex);
	MarkPackageDirty();
#endif
}
