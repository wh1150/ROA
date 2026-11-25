#pragma once

#include "TerVFXEnvironmentSheetCodec.h"

class AActor;
class APostProcessVolume;

namespace TerVFXEnvironmentCapture
{
	struct FCaptureOptions
	{
		bool bSky = true;
		bool bWeather = true;
		bool bPostProcess = true;
		bool bKeyLight = false;
		ALight* KeyLight = nullptr;
	};
	/** Builds the installed UDS/UDW layout from local class defaults; no placed actors required. */
	bool PrepareDefaults(TerVFXEnvironmentSheet::FPreparedSnapshot& Out, FString& Error);
	/** Reads assigned actors into transient configurations without changing the source actors. */
	bool Prepare(AActor* Sky, AActor* Weather, APostProcessVolume* PostProcess,
		TerVFXEnvironmentSheet::FPreparedSnapshot& Out, FString& Error, const FCaptureOptions& Options = FCaptureOptions());
}
