// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"

class UStaticMesh;

/**
 * Mesh-shaped cutouts: each mesh in UTerDecalSettings::CutoutShapes is baked into a signed distance field slot of
 * one volume texture (CutoutShapeAtlas). MF_TerCutout samples it in the cutout's local space.
 *
 * Slot layout: the atlas is (Resolution * SlotCount) x Resolution x Resolution, G8. A voxel holds
 * 0.5 + 0.5 * (signed distance / largest half extent of the shape box), clamped; below 0.5 is inside.
 */
namespace TerCutoutShapes
{
	/** The local-space box a shape is baked in: the mesh bounds with a margin so the surface never touches the edge. */
	TERGAME_API FBox GetShapeLocalBox(const UStaticMesh* Mesh);

	/** Atlas slot of Mesh, or INDEX_NONE when it is not registered. */
	TERGAME_API int32 FindShapeSlot(const UStaticMesh* Mesh);

#if WITH_EDITOR
	/** Atlas slot of Mesh; registers and bakes it first when needed. INDEX_NONE on failure. */
	TERGAME_API int32 EnsureShape(UStaticMesh* Mesh);

	/** Rebuilds the whole atlas and the fill meshes from CutoutShapes and saves them. */
	TERGAME_API bool RebakeAtlas();

	/** Fill mesh of a registered shape (the baked field's surface); rebakes once when it is missing. */
	TERGAME_API UStaticMesh* GetCapMesh(UStaticMesh* Mesh);
#endif
}
