#pragma once

#include "Animation/TrajectoryTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerGASPAnimationLibrary.generated.h"

class UAnimInstance;

UCLASS()
class TERGAME_API UTerGASPAnimationLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Applies the active character turn request to GASP trajectory facing. */
	UFUNCTION(BlueprintCallable, Category="Ter|Character Animation|GASP", meta=(BlueprintThreadSafe))
	static bool ApplyGASPCharacterTurnTrajectory(const UAnimInstance* AnimInstance, UPARAM(ref) FTransformTrajectory& Trajectory);
};
