// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "PCGSettings.h"
#include "MapRoadPCGSettings.generated.h"

class UStaticMesh;

USTRUCT()
struct FMapRoadPath
{
	GENERATED_BODY()
	UPROPERTY()
	TArray<FVector> Points;
	UPROPERTY()
	TArray<float> Widths;
};

UCLASS()
class TEREDITOR_API UMapRoadPCGSettings : public UPCGSettings
{
	GENERATED_BODY()
public:
	UPROPERTY()
	TArray<FMapRoadPath> Roads;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY()
	FTransform MapTransform;
	UPROPERTY()
	int32 RoadSeed = 0;
	virtual FName GetDefaultNodeName() const override { return TEXT("MapRoadSplines"); }
	virtual FText GetDefaultNodeTitle() const override { return NSLOCTEXT("MapGenerator", "RoadPCG", "Spawn Map Road Splines"); }
	virtual EPCGSettingsType GetType() const override { return EPCGSettingsType::Spawner; }
protected:
	virtual TArray<FPCGPinProperties> InputPinProperties() const override { return {}; }
	virtual TArray<FPCGPinProperties> OutputPinProperties() const override { return DefaultPointOutputPinProperties(); }
	virtual FPCGElementPtr CreateElement() const override;
};
