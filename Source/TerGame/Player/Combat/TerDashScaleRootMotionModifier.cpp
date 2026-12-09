#include "Player/Combat/TerDashScaleRootMotionModifier.h"

#include "GameFramework/Character.h"
#include "Player/Component/TerCharacterMovementComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDashScaleRootMotionModifier)

FTransform UTerDashScaleRootMotionModifier::ProcessRootMotion(const FTransform& InRootMotion, const float DeltaSeconds)
{
	const float Ratio = GetDashDistanceRatio();
	FTransform FinalRootMotion = InRootMotion;
	FinalRootMotion.ScaleTranslation(FVector(Scale.X * Ratio, Scale.Y * Ratio, Scale.Z));
	return FinalRootMotion;
}

float UTerDashScaleRootMotionModifier::GetDashDistanceRatio() const
{
	const ACharacter* Character = Cast<ACharacter>(GetActorOwner());
	const UTerCharacterMovementComponent* Movement = Character
		? Cast<UTerCharacterMovementComponent>(Character->GetCharacterMovement()) : nullptr;
	if (!Movement || ReferenceDashSpeed <= 0.f)
	{
		return 1.f;
	}
	return FMath::Max(0.f, Movement->GetEffectiveDashSpeed() / ReferenceDashSpeed);
}
