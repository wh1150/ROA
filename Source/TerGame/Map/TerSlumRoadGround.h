#pragma once
#include "CoreMinimal.h"

class UPCGPolyLineData;
class UWorld;

/** Options for stamping the Landscape2 road groove along a corridor spline. */
struct FTerSlumRoadGroundOptions
{
	FString StampFile;            // Straightened Landscape2 stamp (see Saved/SlumPlan/road_stamp.py)
	FString LandscapeLabel;       // Target landscape label (the visible one with that label is used)
	FString OwnerName;            // Used to name the corridor's own edit layer
	double StartOffset = 0;       // Where along the stamp the spline starts (cm)
	double DepthScale = 1;
	double EdgeFade = 100;        // cm faded at the lateral edges of the stamp
	double EndFade = 300;         // cm faded at both spline ends
	double SeamFade = 400;        // cm crossfade where the stamp repeats
	TFunction<double(const FVector2D&)> WidthScale; // Optional: groove width multiplier at a centerline point (unset: 1)
};

namespace TerSlumRoadGround
{
#if WITH_EDITOR
	/** Clears the corridor's edit layer and writes the stamp heights and paint weights along the polyline. Returns a short report. */
	TERGAME_API FString Apply(UWorld* World, const TArray<const UPCGPolyLineData*>& Lines, const FTerSlumRoadGroundOptions& Options);
#endif
}
