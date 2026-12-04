// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "PCGSettings.h"
#include "Engine/DataTable.h"
#include "PCGTerShantyClusters.generated.h"

/**
 * Ter Shanty Clusters: lays out a shanty town inside a closed spline.
 *
 * Phase 1 (this version): free-space mask (zone - roads - detail zones - manual houses), road-separated areas,
 * irregular blocks grown from world-anchored cluster centres, alleys between the blocks, access check, debug view.
 * Houses, fences and drop wires come in later phases (pins already reserved).
 *
 * Inputs: Zone (the closed area spline), Roads (ShantyRoad splines), DetailZones (DetailZone splines).
 * Outputs: Blocks (one point per block), BlockOutlines (polygon vertices), AlleyData (alley centre cells).
 */
UCLASS(BlueprintType, ClassGroup = (Procedural))
class TERGAME_API UPCGTerShantyClustersSettings : public UPCGSettings
{
	GENERATED_BODY()
public:
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override { return FName(TEXT("TerShantyClusters")); }
	virtual FText GetDefaultNodeTitle() const override { return NSLOCTEXT("TerShantyClusters", "Title", "Ter Shanty Clusters"); }
	virtual FText GetNodeTooltipText() const override;
	virtual EPCGSettingsType GetType() const override { return EPCGSettingsType::Spatial; }
#endif

protected:
	virtual TArray<FPCGPinProperties> InputPinProperties() const override;
	virtual TArray<FPCGPinProperties> OutputPinProperties() const override;
	virtual FPCGElementPtr CreateElement() const override;

public:
	UPROPERTY(EditAnywhere, Category="Area Tool")
    bool bGenerateAreaInfrastructure = false;
    UPROPERTY(EditAnywhere, Category="Area Tool")
    FString RoadLandscapeLabel = TEXT("Landscape");
    UPROPERTY(EditAnywhere, Category="Area Tool")
    TArray<TSubclassOf<class ATerShantyHouse>> AreaHouses;
    UPROPERTY(EditAnywhere, Category="Area Tool")
    TSubclassOf<class ATerSplineActor> AlleyRoadClass;
    UPROPERTY(EditAnywhere, Category="Area Tool")
    TSubclassOf<class ATerSplineActor> PoleLineClass;
    UPROPERTY(EditAnywhere, Category="Area Tool")
    TSubclassOf<AActor> FenceClass;
    UPROPERTY(EditAnywhere, Category="Area Tool", meta=(PCG_Overridable, ClampMin="500", Units="cm"))
    double PoleSpacing = 2200;
    /** Layout seed (the node's own Seed setting is combined with the component seed by PCG; this one is world-anchored). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clusters", meta = (PCG_Overridable))
	int32 LayoutSeed = 1337;

	/** Distance between cluster centres (cm). Roughly the block size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clusters", meta = (PCG_Overridable, ClampMin = "400", Units = "cm"))
	double ClusterSpacing = 3000.0;

	/** 0..1: how far centres wander from the lattice and how much cluster sizes differ. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clusters", meta = (PCG_Overridable, ClampMin = "0", ClampMax = "1"))
	double ClusterSizeJitter = 0.35;

	/** 0..1: waviness of the block edges. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clusters", meta = (PCG_Overridable, ClampMin = "0", ClampMax = "1"))
	double BlockShapeIrregularity = 0.35;

	/** Blocks smaller than this (m^2) are merged into their neighbours or left as vacant land. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clusters", meta = (PCG_Overridable, ClampMin = "10"))
	double MinimumBlockArea = 180.0;

	/** Blocks thinner than this (inscribed diameter, cm) are left as vacant land. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clusters", meta = (PCG_Overridable, ClampMin = "100", Units = "cm"))
	double MinimumBlockWidth = 600.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alleys", meta = (PCG_Overridable, ClampMin = "50", Units = "cm"))
	double AlleyWidth = 240.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alleys", meta = (PCG_Overridable, ClampMin = "50", Units = "cm"))
	double MinimumAlleyWidth = 160.0;

	/** Put an alley along the zone outline where no road runs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alleys", meta = (PCG_Overridable))
	bool bEdgeAlley = true;

	/** Free space kept between the road surface and the blocks (cm, each side). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Roads", meta = (PCG_Overridable, ClampMin = "0", Units = "cm"))
	double RoadClearance = 150.0;

	/** Road width used when a road spline does not come from a Ter spline road actor (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Roads", meta = (PCG_Overridable, ClampMin = "100", Units = "cm"))
	double RoadDefaultWidth = 600.0;

	/** Houses: DT rows of FTerPCGBuildingRow whose ActorClass is a Ter shanty house (its HouseType is placed as instanced pieces). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses")
	TSoftObjectPtr<UDataTable> HouseTable = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/Ter/Map/Shanty/PCG/DT_ShantyHouses.DT_ShantyHouses")));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses", meta = (PCG_Overridable))
	bool bPlaceHouses = true;

	/** Houses per cluster (a target: small or awkward blocks get fewer). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses", meta = (PCG_Overridable, ClampMin = "1"))
	int32 HouseCountMin = 5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses", meta = (PCG_Overridable, ClampMin = "1"))
	int32 HouseCountMax = 6;

	/** Free gap kept between two houses (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses", meta = (PCG_Overridable, ClampMin = "0", Units = "cm"))
	double MinimumHouseSpacing = 60.0;

	/** Extra distance between a road and the houses that face it (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses", meta = (PCG_Overridable, ClampMin = "0", Units = "cm"))
	double HouseRoadSetback = 150.0;

	/** Random turn of each house (degrees, +-). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses", meta = (PCG_Overridable, ClampMin = "0", ClampMax = "30"))
	double HouseRotationJitter = 4.0;

	/** Fence line inside the block edge (cm); houses stay behind it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses", meta = (PCG_Overridable, ClampMin = "0", Units = "cm"))
	double FenceOffset = 50.0;

	/** Free ground kept in front of each door (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses", meta = (PCG_Overridable, ClampMin = "30", Units = "cm"))
	double DoorClearance = 90.0;

	/** Largest ground slope under a footprint (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses", meta = (PCG_Overridable, ClampMin = "0", ClampMax = "45"))
	double MaxHouseSlope = 12.0;

	/** Largest height difference under a footprint, filled by the foundation (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses", meta = (PCG_Overridable, ClampMin = "0", Units = "cm"))
	double MaxFoundationHeight = 200.0;

	/** 0: blocks need a road (directly or along alleys). 1: open ground outside the zone also counts as access. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses", meta = (PCG_Overridable, ClampMin = "0", ClampMax = "1"))
	int32 AccessMode = 0;

	/** Manual houses (World Partition actor labels starting with these) are masked out, loaded or not. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Masking")
	TArray<FString> OccupiedLabelPrefixes = { TEXT("SG_House"), TEXT("VG_House") };

	/** Classifier cell size (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Advanced", meta = (ClampMin = "25", Units = "cm"))
	double CellSize = 100.0;

	/** ETerShantyDebug flags: 1 mask, 2 centres, 4 blocks, 8 alleys, 16 ids, 64 houses (footprint, door, wire anchor, failures). Editor only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug", meta = (PCG_Overridable))
	int32 DebugDrawMode = 95;

	/** Editor only: when set, the layout (blocks, alleys, masks, stats) is also written as JSON to this file. For checks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug")
	FString DebugExportPath;
};

class FPCGTerShantyClustersElement : public IPCGElement
{
public:
	virtual bool IsCacheable(const UPCGSettings* InSettings) const override { return false; }
protected:
	// Reads actors, World Partition descriptors and writes the debug component: game thread only.
	virtual bool CanExecuteOnlyOnMainThread(FPCGContext* Context) const override { return true; }
	virtual bool ExecuteInternal(FPCGContext* Context) const override;
};
