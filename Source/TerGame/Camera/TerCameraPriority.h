#pragma once

#include "CoreMinimal.h"
#include "TerCameraPriority.generated.h"

/** Central priority order for gameplay camera requests. Cinematics use a separate view-target path. */
UENUM(BlueprintType)
enum class ETerCameraRequestPriority : uint8
{
	Exploration = 0,
	Sprint = 5,
	Combat = 10,
	LockOn = 20,
	Charge = 25,
	BossPattern = 30,
	Rest = 35,
	Fixed = 40,
	UI = 50,
	QTE = 60,
	Execution = 70,
	CompanionAim = 100,
};
