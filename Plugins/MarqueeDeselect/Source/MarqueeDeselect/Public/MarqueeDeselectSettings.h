#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "MarqueeDeselectSettings.generated.h"

/** Editor Preferences > Plugins > Marquee Deselect */
UCLASS(config = EditorPerProjectUserSettings, meta = (DisplayName = "Marquee Deselect"))
class MARQUEEDESELECT_API UMarqueeDeselectSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/**
	 * Ctrl + Win + left-drag in a perspective level viewport removes the selected actors inside the rectangle from the selection.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Marquee Deselect")
	bool bEnabled = true;

	/** Mouse travel (in Slate units) before a Ctrl + Win + left press becomes a drag. */
	UPROPERTY(config, EditAnywhere, Category = "Marquee Deselect", meta = (ClampMin = "1.0", ClampMax = "50.0"))
	float DragThreshold = 5.0f;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
