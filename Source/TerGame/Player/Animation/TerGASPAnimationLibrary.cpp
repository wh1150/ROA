#include "Player/Animation/TerGASPAnimationLibrary.h"

#include "Animation/AnimInstance.h"
#include "Character/TerCharacter.h"
#include "Player/Component/TerCharacterMovementComponent.h"

bool UTerGASPAnimationLibrary::ApplyGASPCharacterTurnTrajectory(const UAnimInstance* AnimInstance, FTransformTrajectory& Trajectory)
{
	const ATerCharacter* Character = AnimInstance ? Cast<ATerCharacter>(AnimInstance->GetOwningActor()) : nullptr;
	const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	return Movement && Movement->ApplyGASPCharacterTurnTrajectory(Trajectory);
}
