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
class UPCGComponent;
class UPCGGraph;
class UStaticMesh;
class UBoxComponent;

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

	// Calibration points are source-image pixels; their distance is unaffected by the Y flip.
	UFUNCTION(CallInEditor, Category = "Map Generation|Scale")
	void CalibrateScale();

	UFUNCTION(CallInEditor, Category = "Map Generation|Scale")
	void ApplyScale();

	UFUNCTION(CallInEditor, Category = "Map Generation|Placement")
	void GenerateSplinePlacement();

	UFUNCTION(CallInEditor, Category = "Map Generation|Placement")
	void ClearSplinePlacement();

	UFUNCTION(CallInEditor, Category = "Map Generation|Settlement PCG")
	void GenerateSettlementPCG();

	UFUNCTION(CallInEditor, Category = "Map Generation|Settlement PCG")
	void ClearSettlementPCG();

private:
	friend struct FMapGeneratorTestAccess;

	void ResetResult();
	void CreatePreviewSplines();
	void CapturePreviewEdits();
	void UpdateBuildings();
	bool CanEditGeneratedMap();
	bool HasAppliedScale() const;

	UPROPERTY(VisibleAnywhere, Category = "Map Generation")
	TObjectPtr<USceneComponent> SceneRoot;

	// PCG registers before the first image import, so it needs non-empty bounds from the start.
	UPROPERTY(VisibleAnywhere, Category = "Map Generation")
	TObjectPtr<UBoxComponent> GenerationBounds;

	UPROPERTY(VisibleAnywhere, Category = "Map Generation|Placement")
	TObjectPtr<UPCGComponent> PlacementComponent;

	UPROPERTY(VisibleAnywhere, Category = "Map Generation|Settlement PCG")
	TObjectPtr<UPCGComponent> SettlementComponent;

	UPROPERTY(VisibleInstanceOnly, Instanced, Category = "Map Generation|Settlement PCG")
	TObjectPtr<UPCGGraph> SettlementGraph;

	// A runtime container keeps baked PCG instances visible when the editor-only generator is stripped.
	UPROPERTY(VisibleInstanceOnly, Category = "Map Generation|Settlement PCG")
	TObjectPtr<AActor> SettlementTarget;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Settlement PCG")
	TArray<TSoftObjectPtr<UStaticMesh>> SlumMeshes;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Settlement PCG")
	TArray<TSoftObjectPtr<UStaticMesh>> DetailMeshes;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Settlement PCG")
	TArray<TSoftObjectPtr<UStaticMesh>> RoadMeshes;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Settlement PCG")
	int32 SettlementSeed = 2710;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Settlement PCG", meta = (ClampMin = "0", ClampMax = "20"))
	int32 DetailsPerBuilding = 2;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Settlement PCG", meta = (ClampMin = "0", Units = "m"))
	double MinimumRoadLengthMeters = 3.0;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Settlement PCG", meta = (Units = "cm"))
	double RoadSurfaceHeight = 10.0;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Input")
	TObjectPtr<UTexture2D> MaskTexture;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Processing", meta = (ClampMin = "1"))
	int32 MinimumRegionArea = 16;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Processing", meta = (ClampMin = "0.0"))
	double SimplificationTolerance = 1.5;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Scale", meta = (ClampMin = "0.001", Units = "cm"))
	double WorldUnitsPerPixel = 10.0;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Scale")
	FVector2D CalibrationPixelA = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Scale")
	FVector2D CalibrationPixelB = FVector2D(100.0, 0.0);

	UPROPERTY(EditAnywhere, Category = "Map Generation|Scale", meta = (ClampMin = "0.001", Units = "m"))
	double CalibrationDistanceMeters = 10.0;

	// The scale currently used by editable spline coordinates, not the pending setting above.
	UPROPERTY(VisibleInstanceOnly, Category = "Map Generation|Scale")
	double AppliedWorldUnitsPerPixel = 10.0;

	UPROPERTY()
	double AppliedPreviewHeight = 10.0;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Preview")
	double PreviewHeight = 10.0;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Buildings", meta = (ClampMin = "1.0"))
	double BuildingHeight = 500.0;

	UPROPERTY(VisibleAnywhere, Category = "Map Generation|Result")
	int32 BuildingPolygonCount = 0;

	UPROPERTY(VisibleAnywhere, Category = "Map Generation|Result")
	int32 RoadPolygonCount = 0;

	UPROPERTY(VisibleAnywhere, Category = "Map Generation|Result")
	int32 HoleCount = 0;

	UPROPERTY(VisibleAnywhere, Transient, Category = "Map Generation|Result")
	FString LastResult;

	UPROPERTY()
	TArray<TObjectPtr<USplineComponent>> PreviewSplines;

	UPROPERTY(VisibleInstanceOnly, Category = "Map Generation|Buildings")
	TArray<TObjectPtr<AMapBuilding>> GeneratedBuildings;

	UPROPERTY()
	TMap<int32, TObjectPtr<AMapBuilding>> BuildingsByPolygon;

	UPROPERTY()
	FMapImageProcessResult ProcessedResult;

	// Keep the imported image geometry separate from spline edits.
	UPROPERTY()
	FMapImageProcessResult SourceResult;

	UPROPERTY(VisibleInstanceOnly, Instanced, Category = "Map Generation|Placement")
	TObjectPtr<UPCGGraph> PlacementGraph;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Placement")
	EMapImageRegionType PlacementRegion = EMapImageRegionType::Building;

	// Set exactly one of PlacementMesh and PlacementActorClass.
	UPROPERTY(EditAnywhere, Category = "Map Generation|Placement")
	TObjectPtr<UStaticMesh> PlacementMesh;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Placement", meta = (OnlyPlaceable))
	TSubclassOf<AActor> PlacementActorClass;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Placement", meta = (ClampMin = "0.01", Units = "m"))
	double PlacementSpacingMeters = 5.0;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Placement", meta = (ClampMin = "0.0", Units = "m"))
	double PlacementStartOffsetMeters = 0.0;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Placement", meta = (Units = "m"))
	FVector PlacementOffsetMeters = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Map Generation|Placement")
	FRotator PlacementRotationOffset = FRotator::ZeroRotator;
};
