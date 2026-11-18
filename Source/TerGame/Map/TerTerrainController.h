// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Containers/Ticker.h"
#include "TerTerrainController.generated.h"

class USplineComponent;
class ALandscape;

/**
 * World height rules for a map, written non-destructively into its own landscape edit layer.
 *
 * Inside AffectedArea the ground follows a constant grade: BaseHeight at SlopeOrigin, rising by GradePercent
 * along SlopeDirectionYaw, capped at PlateauHeight. Inside PlateauArea it is flat at PlateauHeight. Outside
 * AffectedArea the result fades back to the untouched landscape over FalloffDistance.
 * The layer holds only the difference to the layers below it, so deleting the layer (or this actor and
 * pressing Clear) restores the original terrain.
 */
UCLASS()
class TERGAME_API ATerTerrainController : public AActor
{
	GENERATED_BODY()
public:
	ATerTerrainController();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Terrain")
	TObjectPtr<USceneComponent> Root;

	/** Closed outline of the region whose height this actor controls. Edit its points in the viewport. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Terrain")
	TObjectPtr<USplineComponent> AffectedArea;

	/** Closed outline of the flat high ground (factory plateau). Must lie inside AffectedArea. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Terrain")
	TObjectPtr<USplineComponent> PlateauArea;

	/** Landscape to edit. Empty = the first landscape in the level. */
	UPROPERTY(EditAnywhere, Category = "Terrain")
	TObjectPtr<ALandscape> Landscape;

	/** Name of the edit layer this actor owns. Created on first Apply. */
	UPROPERTY(EditAnywhere, Category = "Terrain")
	FName EditLayerName = TEXT("TerTerrainController");

	/** Height of the low ground (world Z, cm). */
	UPROPERTY(EditAnywhere, Category = "Terrain|Slope", meta = (Units = "cm"))
	float BaseHeight = 0.f;

	/** A point on the line where the slope starts at BaseHeight (world XY, cm). */
	UPROPERTY(EditAnywhere, Category = "Terrain|Slope")
	FVector2D SlopeOrigin = FVector2D::ZeroVector;

	/** Direction the ground rises towards (degrees, world yaw). */
	UPROPERTY(EditAnywhere, Category = "Terrain|Slope", meta = (ClampMin = "-180", ClampMax = "180"))
	float SlopeDirectionYaw = 0.f;

	/** Rise per run in percent (8 = 8 % = 4.6 degrees). */
	UPROPERTY(EditAnywhere, Category = "Terrain|Slope", meta = (ClampMin = "0", ClampMax = "100"))
	float GradePercent = 8.f;

	/** Height of the plateau above BaseHeight (cm). The slope stops rising here as well. */
	UPROPERTY(EditAnywhere, Category = "Terrain|Plateau", meta = (Units = "cm", ClampMin = "0"))
	float PlateauHeight = 6900.f;

	/** Distance over which the edit fades into the untouched landscape outside AffectedArea. */
	UPROPERTY(EditAnywhere, Category = "Terrain|Blend", meta = (Units = "cm", ClampMin = "0"))
	float FalloffDistance = 8000.f;

	/** Width of the soft edge between the slope and the plateau. */
	UPROPERTY(EditAnywhere, Category = "Terrain|Blend", meta = (Units = "cm", ClampMin = "0"))
	float PlateauEdgeSoftness = 300.f;

	/** Write the height rules into the edit layer. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Terrain")
	void Apply();

	/** Reset the edit layer to zero (original terrain). */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Terrain")
	void Clear();

	/** Target ground height at a world XY, ignoring the falloff band. For tools that place things on the result. */
	UFUNCTION(BlueprintPure, Category = "Terrain")
	float GetRuleHeight(FVector2D WorldXY) const;

	/** Replace an area outline with these world XY points (closed, linear). Used by setup scripts. */
	UFUNCTION(BlueprintCallable, Category = "Terrain")
	void SetAreaPoints(bool bPlateau, const TArray<FVector2D>& WorldPoints);

	/** Re-apply automatically (after a short pause) when an area spline is edited, in the viewport or with the PCG mode tools. */
	UPROPERTY(EditAnywhere, Category = "Terrain")
	bool bAutoApplyOnAreaEdit = true;

	/** Component tags the PCG mode Draw Spline Surface tool uses to pick the spline (data instance names). */
	static const FName AffectedTag;
	static const FName PlateauTag;

	virtual void PostLoad() override;
	virtual void PostRegisterAllComponents() override;
	virtual void UnregisterAllComponents(bool bForReregister = false) override;

private:
	void WriteLayer(bool bClear);
	/** The area spline, re-found by tag or name if the pointer was lost (the PCG mode tools swap components on cancel). */
	USplineComponent* GetArea(bool bPlateau);
#if WITH_EDITOR
	void OnObjectChanged(UObject* Object, struct FPropertyChangedEvent& Event);
	FDelegateHandle ChangedHandle;
	FTSTicker::FDelegateHandle ApplyTicker;
#endif
};
