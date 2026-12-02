#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MarqueeDeselectLibrary.generated.h"

class FLevelEditorViewportClient;

UCLASS()
class MARQUEEDESELECT_API UMarqueeDeselectLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Removes the selected actors inside a pixel rectangle of the active perspective level viewport from the selection,
	 * using the same rules as the Ctrl + Win + drag gesture. Returns the number of actors deselected (-1 if no viewport).
	 */
	UFUNCTION(BlueprintCallable, Category = "Marquee Deselect")
	static int32 DeselectSelectedActorsInViewportRect(int32 X0, int32 Y0, int32 X1, int32 Y1);

	/** Shared implementation used by the input processor and the scripting entry point. */
	static int32 DeselectInRect(FLevelEditorViewportClient& ViewportClient, const FIntPoint& A, const FIntPoint& B);
};
