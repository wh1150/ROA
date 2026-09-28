// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MapImport/MapImageTypes.h"
#include "MapGenerater.generated.h"

class USceneComponent;
class USplineComponent;
class UTexture2D;
class AMapBuilding;

UCLASS()
class TEREDITOR_API AMapGenerater : public AActor
{
	GENERATED_BODY()

public:
	AMapGenerater();

	virtual bool IsEditorOnly() const override { return true; }

	const FMapImageProcessResult& GetProcessedResult() const { return ProcessedResult; }

	UFUNCTION(CallInEditor, Category = "Map Generation")
	void ProcessImage();

	UFUNCTION(CallInEditor, Category = "Map Generation")
	void ClearPreview();

	UFUNCTION(CallInEditor, Category = "Map Generation")
	void GenerateBuildings();

	UFUNCTION(CallInEditor, Category = "Map Generation")
	void ClearGeneratedBuildings();

private:
	void ResetResult();
	void CreatePreviewSplines();

	UPROPERTY(VisibleAnywhere, Category = "Map Generation")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Input")
	TObjectPtr<UTexture2D> MaskTexture;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Processing", meta = (ClampMin = "1"))
	int32 MinimumRegionArea = 16;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Processing", meta = (ClampMin = "0.0"))
	double SimplificationTolerance = 1.5;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Preview", meta = (ClampMin = "0.001"))
	double WorldUnitsPerPixel = 10.0;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Preview")
	double PreviewHeight = 10.0;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Buildings", meta = (ClampMin = "1.0"))
	double BuildingHeight = 500.0;

	UPROPERTY(VisibleAnywhere, Transient, Category = "Map Generation|Result")
	int32 BuildingPolygonCount = 0;

	UPROPERTY(VisibleAnywhere, Transient, Category = "Map Generation|Result")
	int32 RoadPolygonCount = 0;

	UPROPERTY(VisibleAnywhere, Transient, Category = "Map Generation|Result")
	int32 HoleCount = 0;

	UPROPERTY(VisibleAnywhere, Transient, Category = "Map Generation|Result")
	FString LastResult;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USplineComponent>> PreviewSplines;

	UPROPERTY(VisibleInstanceOnly, Category = "Map Generation|Buildings")
	TArray<TObjectPtr<AMapBuilding>> GeneratedBuildings;

	FMapImageProcessResult ProcessedResult;
};
