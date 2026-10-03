#pragma once

#include "Camera/PlayerCameraManager.h"
#include "TerPlayerCameraManager.generated.h"

class FDebugDisplayInfo;
class UCanvas;

/**
 * Ter player camera manager. Shakes and camera modifiers run here on top of the view target.
 * Cinematic priority (blocking gameplay shakes and modifiers) will be added here later.
 */
UCLASS(NotPlaceable)
class TERGAME_API ATerPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	ATerPlayerCameraManager(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos) override;
};
