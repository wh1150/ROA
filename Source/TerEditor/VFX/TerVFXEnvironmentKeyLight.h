#pragma once

#include "TerVFXEnvironmentPreview.h"

class ULocalLightComponent;

namespace TerVFXEnvironmentKeyLight
{
	bool Capture(ALight* Source, FTerVFXKeyLightSettings& Out, FString& Error);
	bool Validate(const FTerVFXKeyLightSettings& Settings, FString& Error);
	/** Checks every assigned target before any scene changes; only the selected type is required. */
	bool ValidateTargets(const ATerVFXEnvironmentPreview* Preview, FString& Error);
	void Apply(ATerVFXEnvironmentPreview* Preview);
}
