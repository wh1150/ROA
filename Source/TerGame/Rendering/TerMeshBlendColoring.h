// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Rendering/TerCustomStencil.h"

struct FTerMeshBlendColoringNode
{
	FBox WorldBounds = FBox(ForceInit);
	float PaddingCm = 0.0f;
	bool bIsFixed = false;
	int32 FixedColor = 0;
};

struct FTerMeshBlendColoringResult
{
	TArray<int32> AssignedColors;
	int32 ConflictCount = 0;
	int32 MaxColorUsed = 0;
};

namespace TerMeshBlend
{
	/**
	 * Builds a spatial-hash adjacency graph over padded AABBs and colors non-fixed nodes
	 * via DSATUR within [MinColorId, MaxColorId]. Falls back to minimum-conflict color on saturation.
	 */
	TERGAME_API FTerMeshBlendColoringResult AssignMeshBlendIds(
		TConstArrayView<FTerMeshBlendColoringNode> Nodes,
		int32 MinColorId = TerCustomStencil::MeshBlendFirstObjectId,
		int32 MaxColorId = TerCustomStencil::MeshBlendIdMax,
		float CellSizeCm = 200.0f);

	/**
	 * Splits repeated transforms of one StaticMesh into non-adjacent color buckets so each
	 * bucket can use its own UInstancedStaticMeshComponent with a distinct Stencil ID.
	 */
	TERGAME_API TArray<TArray<FTransform>> SplitTransformsIntoBlendBuckets(
		const FBox& LocalMeshBounds,
		TConstArrayView<FTransform> Transforms,
		float PaddingCm = 36.0f);
}
