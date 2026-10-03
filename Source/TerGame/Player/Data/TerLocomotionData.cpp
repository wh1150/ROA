#include "Player/Data/TerLocomotionData.h"

#include "Curves/CurveFloat.h"
#include "UObject/ConstructorHelpers.h"

UTerLocomotionData::UTerLocomotionData()
{
	static ConstructorHelpers::FObjectFinder<UCurveFloat> StrafeSpeedCurve(
		TEXT("/Game/GASP/Blueprints/Data/Curve_StrafeSpeedMap.Curve_StrafeSpeedMap"));
	StrafeSpeedMapCurve = StrafeSpeedCurve.Object;
}
