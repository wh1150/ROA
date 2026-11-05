#include "Player/Component/TerRideAimComponent.h"

UTerRideAimComponent::UTerRideAimComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerRideAimComponent::Reset()
{
	bRiding = false;
	bSteering = false;
	bThrowing = false;
	AimYawDelta = 0.0f;
	AimPitchDelta = 0.0f;
}
