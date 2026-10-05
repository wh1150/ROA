// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MapBuilding.generated.h"

class UDynamicMeshComponent;

UCLASS()
class TERGAME_API AMapBuilding : public AActor
{
	GENERATED_BODY()

public:
	AMapBuilding();

	virtual void OnConstruction(const FTransform& Transform) override;
#if WITH_EDITOR
	virtual void PostEditUndo() override;
#endif

	void SetFootprint(const TArray<FVector2D>& InFootprint, double InHeight);

private:
	void RebuildMesh();

	UPROPERTY(VisibleAnywhere, Category = "Map Building")
	TObjectPtr<UDynamicMeshComponent> DynamicMeshComponent;

	UPROPERTY(EditAnywhere, Category = "Map Building", meta = (ClampMin = "1.0"))
	double Height = 500.0;

	UPROPERTY(EditAnywhere, Category = "Map Building")
	TArray<FVector2D> Footprint;
};
