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
	 * Ctrl + left-drag in a perspective level viewport removes the selected actors inside the rectangle from the selection.
	 * While enabled this replaces the engine's "Ctrl + left-drag moves the selection" shortcut in perspective viewports.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Marquee Deselect")
	bool bEnabled = true;

	/** Mouse travel (in Slate units) before a Ctrl + left press becomes a drag instead of a Ctrl + click. */
	UPROPERTY(config, EditAnywhere, Category = "Marquee Deselect", meta = (ClampMin = "1.0", ClampMax = "50.0"))
	float DragThreshold = 5.0f;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
