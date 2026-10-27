// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MapRoadSpline.generated.h"

class USplineComponent;
class USplineMeshComponent;
class UStaticMesh;

// Runtime road geometry is independent of the editor-only Map Generator.
UCLASS()
class TERGAME_API AMapRoadSpline : public AActor
{
	GENERATED_BODY()
public:
	AMapRoadSpline();
	virtual void OnConstruction(const FTransform& Transform) override;
#if WITH_EDITOR
	virtual void PostEditUndo() override;
#endif
	void Configure(const TArray<FVector>& Points, const TArray<float>& Widths,
		const TArray<TObjectPtr<UStaticMesh>>& Meshes, int32 Seed);

	UFUNCTION(CallInEditor, Category = "Map Road")
	void RebuildRoad();

private:
	UPROPERTY(VisibleAnywhere, Category = "Map Road")
	TObjectPtr<USplineComponent> Spline;

	// Full width in centimeters at each spline control point.
	UPROPERTY(EditAnywhere, Category = "Map Road", meta = (ClampMin = "1"))
	TArray<float> Widths;

	UPROPERTY(EditAnywhere, Category = "Map Road")
	TArray<TObjectPtr<UStaticMesh>> RoadMeshes;

	UPROPERTY(EditAnywhere, Category = "Map Road")
	int32 RandomSeed = 0;

	UPROPERTY()
	// Kept to clean up maps saved with the earlier deformed-segment implementation.
	TArray<TObjectPtr<USplineMeshComponent>> GeneratedSegments;
};
