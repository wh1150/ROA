// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"

/**
 * Shanty layout core (no UObjects; called by the Ter Shanty Clusters PCG node).
 *
 * The 1 m grid is only a classifier (inside / road / detail zone / manual house / alley / block). Everything that comes
 * out of it is vector data: block polygons, alley cells and junctions, later parcels and footprints.
 * Grid cells are anchored to world coordinates (not to the zone), and every random choice is hashed from the seed and
 * a world-anchored cell, so the same input gives the same result and a local edit only changes the area around it.
 */
namespace TerShanty
{
	struct FPolygon2
	{
		TArray<FVector2D> Points;   // world XY, closed (last != first)
		double Area() const;
		bool Contains(const FVector2D& P) const;
		FBox2D Bounds() const;
	};

	struct FPolyline2
	{
		TArray<FVector2D> Points;   // world XY
		double HalfWidth = 300.0;   // cm, including the road clearance
	};

	struct FLayoutParams
	{
		bool bGenerateAreaInfrastructure = false;
		int32 Seed = 1337;
		double CellSize = 100.0;              // cm
		double ClusterSpacing = 3000.0;       // cm, distance between cluster centres
		double ClusterSizeJitter = 0.35;      // 0..1: centre jitter and per-cluster size weight
		double BlockShapeIrregularity = 0.35; // 0..1: noise on the growth cost -> wavy block edges
		double AlleyWidth = 240.0;            // cm
		double MinimumAlleyWidth = 160.0;     // cm
		double MinimumBlockArea = 180.0 * 1e4;// cm^2
		double MinimumBlockWidth = 600.0;     // cm, smallest inscribed diameter a block may have
		double EdgeAlley = 1.0;               // 1: alley along the zone edge where there is no road
		// --- houses (phase 2)
		bool bPlaceHouses = false;
		int32 HouseCountMin = 5;
		int32 HouseCountMax = 6;
		double MinimumHouseSpacing = 60.0;     // cm, free gap between two houses
		double HouseRoadSetback = 150.0;       // cm, extra gap in front of houses that face a road
		double HouseRotationJitter = 4.0;      // degrees
		double FenceOffset = 50.0;             // cm, fence line inside the block edge (space kept free)
		double DoorClearance = 90.0;           // cm, free ground in front of the door
		double MaxHouseSlope = 12.0;           // degrees across the footprint
		double MaxFoundationHeight = 200.0;    // cm, highest - lowest ground under the footprint
		int32 AccessMode = 0;                  // 0: road only, 1: road or open ground outside the zone
	};

	/** One house type the solver may place (from DT_ShantyHouses + UTerShantyHouseType). */
	struct FHouseTypeInfo
	{
		int32 Index = 0;            // row index in the table
		FBox2D Footprint;           // house space XY (bounds incl. eaves)
		FVector2D Front = FVector2D(1, 0);
		FVector Door = FVector::ZeroVector;
		FVector DropWire = FVector::ZeroVector;
		double Weight = 1.0;
	};

	struct FLayoutInput
	{
		TArray<FPolygon2> Zones;        // area to fill
		TArray<FPolyline2> Roads;       // road centre lines with half width (+ clearance)
		TArray<FPolygon2> DetailZones;  // no clusters inside
		TArray<FBox2D> Occupied;        // manual houses / kept structures (conservative boxes)
		double ZoneZ = 0.0;             // for debug drawing / output points
		TArray<FHouseTypeInfo> HouseTypes;
		TFunction<TOptional<double>(double X, double Y)> GroundZ;   // landscape height, unset = no ground
	};

	struct FBlock
	{
		int32 ClusterId = 0;       // stable: hashed from the world cell of the cluster centre
		int32 AreaId = 0;          // connected free region (split by roads)
		FVector2D Center;          // cluster centre
		FVector2D Centroid;        // of the block cells
		double AreaCm2 = 0.0;
		double InscribedRadius = 0.0;
		bool bAccessible = false;  // touches a road or a road-connected alley (or open edge with AccessMode 1)
		FPolygon2 Outline;         // simplified outer outline
		int32 HouseTarget = 0;
		int32 HousesPlaced = 0;
	};

	enum class EHouseFail : uint8 { Fit = 1, Slope = 2, Foundation = 3, NoGround = 4, Access = 5 };

	struct FHouse
	{
		int32 HouseId = 0;         // stable: hash of cluster id and slot
		int32 ClusterId = 0;
		int32 TypeIndex = 0;
		FVector Location;          // house origin (ground level, highest corner)
		double Yaw = 0.0;          // degrees
		FVector2D Corners[4];      // rotated footprint, world XY
		FVector Door;              // world
		FVector DoorOutside;       // world, the free spot in front of the door
		FVector DropWire;          // world
		double Foundation = 0.0;   // cm below Location.Z
		bool bAccessible = false;  // door reaches a road / valid alley over free ground
		int32 AccessSteps = 0;
	};

	struct FFailedHouse { FVector2D P; EHouseFail Reason; };

	struct FAlleyCell
	{
		FVector2D Position;
		int32 AlleyId = 0;         // connected alley network component
		bool bRoadConnected = false;
		bool bJunction = false;    // three or more blocks meet here
	};

	struct FLayoutStats
	{
		int32 GridW = 0, GridH = 0;
		int32 FreeCells = 0, RoadCells = 0, DetailCells = 0, OccupiedCells = 0, AlleyCells = 0;
		int32 Areas = 0, Centers = 0, Blocks = 0, DroppedBlocks = 0, MergedClusters = 0;
		int32 AlleyComponents = 0, IsolatedAlleyComponents = 0, InaccessibleBlocks = 0;
		int32 Houses = 0, HouseTargetSum = 0, BlocksTargetMet = 0, BlocksWithHouses = 0, HousesNoAccess = 0;
		int32 FailFit = 0, FailSlope = 0, FailFoundation = 0, FailNoGround = 0, FailAccess = 0;
		double Milliseconds = 0.0, HouseMilliseconds = 0.0;
	};

	struct FLayoutResult
	{
		TArray<FBlock> Blocks;
		TArray<TArray<FVector2D>> AlleyPaths;
		TArray<TPair<FVector2D, FVector2D>> FrontageGaps;
		TSet<FIntPoint> AccessCells;
		TArray<FAlleyCell> AlleyCenters;   // centre-line cells, thinned to ~2 m
		TArray<FVector2D> DroppedCenters;  // centres that ended in a block too small / too thin
		TArray<FHouse> Houses;
		TArray<FFailedHouse> FailedHouses;
		// debug outlines of the masks
		TArray<FPolygon2> RoadMaskOutlines, DetailMaskOutlines, OccupiedMaskOutlines, UsableOutlines;
		FLayoutStats Stats;
	};

	/** Build the blocks and the alley network. */
	TERGAME_API FLayoutResult BuildLayout(const FLayoutInput& Input, const FLayoutParams& Params, bool bWantMaskOutlines);

	/** Stable 32-bit hash of a seed and a world cell. */
	TERGAME_API uint32 HashCell(int32 Seed, int64 X, int64 Y, uint32 Salt = 0);
}
