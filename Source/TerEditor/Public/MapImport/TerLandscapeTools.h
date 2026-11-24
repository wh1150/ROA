#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerLandscapeTools.generated.h"

/** Editor helpers for OldCity landscape authoring. */
UCLASS()
class TEREDITOR_API UTerLandscapeTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/** Reports the landscape's component layout; with bDryRun=false resamples it (same world size, new quads per component). */
	UFUNCTION(BlueprintCallable, Category = "Ter|Landscape")
	static FString ResampleLandscape(const FString& ActorLabel, int32 NumSubsections, int32 SubsectionSizeQuads, bool bDryRun = true);

	/**
	 * After ResampleLandscape: restores the source Z scale on the resampled landscape and removes the components that
	 * fill areas where the source landscape had no component. Landscapes are told apart by their X scale.
	 */
	UFUNCTION(BlueprintCallable, Category = "Ter|Landscape")
	static FString FixResampledLandscape(const FString& ActorLabel, float SourceScaleXY = 100, bool bDryRun = true);

	/** Rewrites every vertex of the resampled landscape with the bilinear source height (final merged heights), into its first edit layer. */
	UFUNCTION(BlueprintCallable, Category = "Ter|Landscape")
	static FString CopyLandscapeHeights(const FString& ActorLabel, float SourceScaleXY = 100, bool bDryRun = true);

	/** Copies material and target layers (same LayerInfo assets) from a reference landscape and fills one layer everywhere. */
	UFUNCTION(BlueprintCallable, Category = "Ter|Landscape")
	static FString CopyLandscapeLayers(const FString& TargetPath, const FString& ReferenceLabel, FName FillLayer, bool bDryRun = true);

	/**
	 * Writes the final heights and the given paint layer weights of a landscape to a binary file:
	 * int32 W, int32 H, float ScaleX, float ScaleY, float ScaleZ, float LocX, float LocY, float LocZ, float Yaw,
	 * int32 NumLayers, then W*H uint16 heights, then per layer W*H uint8 weights (row-major, X fastest).
	 */
	UFUNCTION(BlueprintCallable, Category = "Ter|Landscape")
	static FString ExportLandscapeData(const FString& ActorLabel, const TArray<FName>& LayerNames, const FString& OutputFile);
};
