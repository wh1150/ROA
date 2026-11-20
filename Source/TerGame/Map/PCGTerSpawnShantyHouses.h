// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "PCGSettings.h"
#include "PCGTerSpawnShantyHouses.generated.h"

class ATerShantyHouse;

/**
 * Ter Spawn Shanty Houses: draws the Houses points of Ter Shanty Clusters as instanced pieces.
 *
 * Every point carries a HouseType (UTerShantyHouseType) and a FoundationDepth. Pieces of all houses that share mesh,
 * material overrides, size class (small / large: cull distance and collision) are put in one PCG-managed ISM
 * component on the zone actor, so PCG removes and reuses them on regeneration like its own Static Mesh Spawner.
 * The rendering settings (cull distances, small piece rules, foundation mesh) come from the house Blueprint base,
 * so instanced houses look like the BP_ShantyHouse actors. Points with bSpawnAsActor are skipped (spawn those
 * with a Spawn Actor node).
 */
UCLASS(BlueprintType, ClassGroup = (Procedural))
class TERGAME_API UPCGTerSpawnShantyHousesSettings : public UPCGSettings
{
	GENERATED_BODY()
public:
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override { return FName(TEXT("TerSpawnShantyHouses")); }
	virtual FText GetDefaultNodeTitle() const override { return NSLOCTEXT("TerSpawnShantyHouses", "Title", "Ter Spawn Shanty Houses"); }
	virtual EPCGSettingsType GetType() const override { return EPCGSettingsType::Spawner; }
#endif
protected:
	virtual TArray<FPCGPinProperties> InputPinProperties() const override { return Super::DefaultPointInputPinProperties(); }
	virtual TArray<FPCGPinProperties> OutputPinProperties() const override { return Super::DefaultPointOutputPinProperties(); }
	virtual FPCGElementPtr CreateElement() const override;
public:
	/** House Blueprint whose rendering / foundation settings are used for the instanced pieces. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	TSoftClassPtr<ATerShantyHouse> StyleSource = TSoftClassPtr<ATerShantyHouse>(FSoftObjectPath(TEXT("/Game/Ter/Map/Shanty/Houses/BP_ShantyHouseBase.BP_ShantyHouseBase_C")));
};

class FPCGTerSpawnShantyHousesElement : public IPCGElement
{
public:
	virtual bool IsCacheable(const UPCGSettings* InSettings) const override { return false; }
protected:
	// Creates components: game thread.
	virtual bool CanExecuteOnlyOnMainThread(FPCGContext* Context) const override { return true; }
	virtual bool ExecuteInternal(FPCGContext* Context) const override;
};
