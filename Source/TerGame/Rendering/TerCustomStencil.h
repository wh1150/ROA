// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Central CustomDepth Stencil band allocation and MeshBlend encoding conventions.
 * Keeps MeshBlend IDs (1..127), runtime dynamic effects (192..245), and fixed
 * cinematic/transition/scan reservations (246, 247, 255) from colliding.
 */
namespace TerCustomStencil
{
	inline constexpr int32 None = 0;

	// MeshBlend band: bits [6:5] = blend size (0..3), bits [4:0] = mesh ID (1..31; 0 is invalid).
	inline constexpr int32 MeshBlendMin = 1;
	inline constexpr int32 MeshBlendMax = 127;
	inline constexpr int32 MeshBlendSizeShift = 5;
	inline constexpr int32 MeshBlendSizeCount = 4;
	inline constexpr int32 MeshBlendIdMask = 0x1F;
	inline constexpr int32 MeshBlendIdMin = 1;
	inline constexpr int32 MeshBlendIdMax = 31;
	inline constexpr int32 LandscapeBlendId = 1;
	inline constexpr int32 MeshBlendFirstObjectId = 2;

	// Shared runtime dynamic effect pool (WeaponScar, DodgeWorldScan, ScanMarker, Inventory).
	inline constexpr int32 DynamicPoolMin = 192;
	inline constexpr int32 DynamicPoolMax = 245;

	// Fixed reservations used by existing gameplay/cinematic systems.
	inline constexpr int32 CinematicMask = 246;
	inline constexpr int32 AreaTransitionExclude = 247;
	inline constexpr int32 ScanOrbit = 255;

	constexpr bool IsMeshBlendStencil(int32 Stencil)
	{
		return Stencil >= MeshBlendMin
			&& Stencil <= MeshBlendMax
			&& (Stencil & MeshBlendIdMask) != 0;
	}

	constexpr int32 EncodeMeshBlendStencil(int32 SizeIndex, int32 MeshId)
	{
		if (SizeIndex < 0 || SizeIndex >= MeshBlendSizeCount
			|| MeshId < MeshBlendIdMin || MeshId > MeshBlendIdMax)
		{
			return None;
		}
		return (SizeIndex << MeshBlendSizeShift) | MeshId;
	}

	constexpr int32 DecodeMeshBlendSize(int32 Stencil)
	{
		return IsMeshBlendStencil(Stencil)
			? ((Stencil >> MeshBlendSizeShift) & 0x3)
			: 0;
	}

	constexpr int32 DecodeMeshBlendId(int32 Stencil)
	{
		return IsMeshBlendStencil(Stencil)
			? (Stencil & MeshBlendIdMask)
			: None;
	}

	constexpr bool IsDynamicPoolStencil(int32 Stencil)
	{
		return Stencil >= DynamicPoolMin && Stencil <= DynamicPoolMax;
	}

	/**
	 * Finds an unused stencil value within [DynamicPoolMin, DynamicPoolMax].
	 * @param World       Optional world whose active bRenderCustomDepth primitives are marked occupied.
	 * @param bPreferHigh True scans 245->192, false scans 192->245.
	 * @param ExtraUsed   Optional extra stencil values to treat as occupied.
	 * @return Unused stencil in [192, 245], or 0 (None) if exhausted.
	 */
	TERGAME_API int32 AcquireDynamicStencil(
		const UWorld* World,
		bool bPreferHigh = true,
		const TSet<int32>* ExtraUsed = nullptr);
}
