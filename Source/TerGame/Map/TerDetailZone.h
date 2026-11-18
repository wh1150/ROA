// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerDetailZone.generated.h"

class USplineComponent;

/**
 * A detail zone (combat area, set piece): flattens the landscape in a circle (own edit layer, shared by all detail zones) and exposes a
 * circular spline "Area" that the shanty/factory zone graphs read (tag DetailZone) to keep houses out of it.
 * Cover is placed by the PCG component of the Blueprint child (BP_DetailZone).
 *
 * The flat height is this actor's Z + HeightOffset. Moving the actor, or changing Radius / EdgeFalloff /
 * HeightOffset, rewrites the terrain under the old and the new circle.
 */
UCLASS()
class TERGAME_API ATerDetailZone : public AActor
{
	GENERATED_BODY()
public:
	ATerDetailZone();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Detail Zone")
	TObjectPtr<USceneComponent> Root;

	/** Circle outline (built from Radius). Read by the zone graphs and the cover graph. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Detail Zone")
	TObjectPtr<USplineComponent> Area;

	/** Radius of the flat, house-free area (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Detail Zone", meta = (Units = "cm", ClampMin = "500"))
	float Radius = 3000.f;

	/** Width of the slope from the flat area back to the surrounding terrain (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Detail Zone|Terrain", meta = (Units = "cm", ClampMin = "0"))
	float EdgeFalloff = 1500.f;

	/** Flat height relative to the actor's Z (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Detail Zone|Terrain", meta = (Units = "cm"))
	float HeightOffset = 0.f;

	/** Off = the zone only clears houses and places cover; the terrain is left alone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Detail Zone|Terrain")
	bool bFlattenTerrain = true;

	/** After a move, set the flat height to the average ground under the new spot (SnapToGround). Off = keep the dragged Z. */
	UPROPERTY(EditAnywhere, Category = "Detail Zone|Terrain")
	bool bSnapToGroundOnMove = true;

	/** Rewrite the terrain automatically when the zone is moved or edited. */
	UPROPERTY(EditAnywhere, Category = "Detail Zone|Terrain")
	bool bAutoUpdateTerrain = true;

	/** Edit layer shared by all detail zones. Created on first use, above the other layers. */
	UPROPERTY(EditAnywhere, Category = "Detail Zone|Terrain")
	FName EditLayerName = TEXT("TerCombatZones");

	/** Write the terrain under this zone now. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Detail Zone")
	void ApplyTerrain();

	/** Move the zone to the average ground height under it (ignoring the detail zone layer). */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Detail Zone")
	void SnapToGround();

	/** Rewrite the detail zone layer for every zone in the level (clears areas no zone covers any more). */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Detail Zone")
	void RebuildAllZones();

	virtual void OnConstruction(const FTransform& Transform) override;
#if WITH_EDITOR
	virtual void PostEditMove(bool bFinished) override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void Destroyed() override;
#endif

private:
	/** XY box of the area this zone wrote last time (to clear it after a move). */
	UPROPERTY()
	FVector2D LastMin = FVector2D::ZeroVector;
	UPROPERTY()
	FVector2D LastMax = FVector2D::ZeroVector;

	bool bRemoving = false;

	FBox2D InfluenceBox() const;
	void UpdateTerrainAround();
	/** Rewrite the detail zone layer inside Region (world XY) from all zones. Empty region = whole landscape. */
	static void WriteRegion(UWorld* World, FName LayerName, const FBox2D& Region, const ATerDetailZone* Ignore);
};
