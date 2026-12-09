#pragma once

#include "Engine/DeveloperSettings.h"
#include "TerCameraOcclusionSettings.generated.h"

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Ter Camera Occlusion"))
class TERGAME_API UTerCameraOcclusionSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override;

	/** Hide meshes within this distance of the camera-to-player segment (cm). */
	UPROPERTY(Config, EditAnywhere, Category="Detection", meta=(ClampMin="0.0", Units="cm"))
	float DetectRadius = 15.0f;

	/** Trim this distance from the player end of the segment (cm). */
	UPROPERTY(Config, EditAnywhere, Category="Detection", meta=(ClampMin="0.0", Units="cm"))
	float PivotEndMargin = 50.0f;

	/** Extra clearance required before a hidden mesh returns (cm). */
	UPROPERTY(Config, EditAnywhere, Category="Restoration", meta=(ClampMin="0.0", Units="cm"))
	float RestoreHysteresis = 20.0f;

	/** Minimum time a mesh remains hidden while detection is active (seconds). */
	UPROPERTY(Config, EditAnywhere, Category="Restoration", meta=(ClampMin="0.0", Units="s"))
	float MinHiddenTime = 0.2f;

	/** Actor or component tag that excludes a mesh from occlusion hiding. */
	UPROPERTY(Config, EditAnywhere, Category="Detection")
	FName ExcludeTag = TEXT("NoOcclusionHide");
};
