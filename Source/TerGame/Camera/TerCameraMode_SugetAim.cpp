#include "Camera/TerCameraMode_SugetAim.h"

UTerCameraMode_SugetAim::UTerCameraMode_SugetAim()
{
	DefaultProfile.ArmLength = 180.0f;
	DefaultProfile.CameraRightOffset = 45.0f;
	DefaultProfile.CameraUpOffset = 10.0f;
	DefaultProfile.PivotHeightOffset = AimHeightOffset;
	DefaultProfile.FieldOfView = 55.0f;
	DefaultProfile.LocationLagSpeed = 0.0f;
	BlendTime = 0.25f;
	CollisionSweepRadius = 10.0f;
	// Ping placement keeps its authored distance regardless of the player's zoom step.
	bApplyUserZoom = false;
}
