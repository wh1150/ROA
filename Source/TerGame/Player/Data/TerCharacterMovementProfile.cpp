#include "Player/Data/TerCharacterMovementProfile.h"

#include "Curves/CurveFloat.h"
#include "UObject/ConstructorHelpers.h"

UTerCharacterMovementProfile::UTerCharacterMovementProfile()
{
	static ConstructorHelpers::FObjectFinder<UCurveFloat> StrafeSpeedCurve(
		TEXT("/Game/GASP/Blueprints/Data/Curve_StrafeSpeedMap.Curve_StrafeSpeedMap"));
	StrafeSpeedMapCurve = StrafeSpeedCurve.Object;
}
