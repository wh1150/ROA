#pragma once

#include "CoreMinimal.h"
#include "PCGSettings.h"
#include "PCGTerSlumCorridor.generated.h"

class ATerShantyHouse;

/** Places complete, authored houses along both sides of a spline using their real layout bounds. */
UCLASS(BlueprintType, ClassGroup = (Procedural))
class TERGAME_API UPCGTerSlumCorridorSettings : public UPCGSettings
{
	GENERATED_BODY()
public:
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override { return TEXT("TerSlumCorridor"); }
	virtual FText GetDefaultNodeTitle() const override { return NSLOCTEXT("TerSlumCorridor", "Title", "Ter Slum Corridor Houses"); }
	virtual EPCGSettingsType GetType() const override { return EPCGSettingsType::Spatial; }
#endif
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses")
	TArray<TSubclassOf<ATerShantyHouse>> HouseClasses;

	/** Long multi-house blocks tried before houses on straight stretches. Need a ShantyBounds box and a ShantyDoor arrow (road side). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Houses")
	TArray<TSubclassOf<AActor>> CombineClasses;

	/** Largest tangent change allowed along a combine's length. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (PCG_Overridable, ClampMin = "0", ClampMax = "45"))
	double MaxCombineTurnDegrees = 10;

	/** Default road width; ATerSlumRoadWidthVolume overrides it where road centerlines pass through a volume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (PCG_Overridable, ClampMin = "100", Units = "cm"))
	double RoadWidth = 1400;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (PCG_Overridable, ClampMin = "0", Units = "cm"))
	double RoadSetback = 100;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (PCG_Overridable, ClampMin = "0", Units = "cm"))
	double HouseSpacing = 60;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (PCG_Overridable))
	bool bAllowCurves = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (PCG_Overridable, ClampMin = "1", ClampMax = "90"))
	double MaxHouseTurnDegrees = 45;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ground")
	bool bProjectToLandscape = true;

	/** Editor only: write the Landscape2 road groove (heights + paint) along the spline into a per-corridor landscape edit layer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road Ground")
	bool bApplyRoadGround = false;

	/** Straightened Landscape2 stamp file (absolute or project-relative). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road Ground")
	FString RoadStampFile = TEXT("Content/Ter/Map/M1_OldCity/Shanty/PCG/SlumRoadStamp.bin");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road Ground")
	FString RoadLandscapeLabel = TEXT("Landscape");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road Ground", meta = (Units = "cm"))
	double RoadStampStartOffset = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Road Ground", meta = (ClampMin = "0"))
	double RoadDepthScale = 1;

	/** Optional editor-generation diagnostics: accepted footprints, transforms and rejection counts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug")
	FString DebugExportPath;
protected:
	virtual TArray<FPCGPinProperties> InputPinProperties() const override;
	virtual FPCGElementPtr CreateElement() const override;
};

class TERGAME_API FPCGTerSlumCorridorElement : public IPCGElement
{
protected:
	virtual bool CanExecuteOnlyOnMainThread(FPCGContext*) const override { return true; }
	/** House/Combine layouts are read from Blueprint markers, which the PCG cache key does not track. */
	virtual bool IsCacheable(const UPCGSettings*) const override { return false; }
	virtual bool ExecuteInternal(FPCGContext* Context) const override;
};
