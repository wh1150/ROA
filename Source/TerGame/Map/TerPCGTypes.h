// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "TerPCGTypes.generated.h"

/** One spawnable building for the PCG zone graphs (DT_ShantyHouses, DT_FactoryBuildings). */
USTRUCT(BlueprintType)
struct FTerPCGBuildingRow : public FTableRowBase
{
	GENERATED_BODY()

	/** Actor class to spawn (a BP_ShantyHouse_* child, or any actor). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PCG")
	FSoftClassPath ActorClass;

	/** Relative chance of being picked. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PCG", meta = (ClampMin = "0"))
	double Weight = 1.0;

	/** Footprint in actor space (cm), used for overlap pruning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PCG")
	FVector BoundsMin = FVector(-300, -300, 0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PCG")
	FVector BoundsMax = FVector(300, 300, 300);

	/** Ter Shanty Clusters: spawn this one as its own actor instead of instanced pieces (houses that need gameplay logic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PCG")
	bool bSpawnAsActor = false;
};
