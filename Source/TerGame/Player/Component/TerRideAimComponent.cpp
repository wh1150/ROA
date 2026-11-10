#include "Player/Component/TerRideAimComponent.h"
#include "Animation/AnimInstance.h"
#include "GameFramework/Actor.h"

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
	SteeringPose = FVector2D::ZeroVector;
}

void UTerRideAimComponent::UpdateSteeringPose(const FRotator& AimDelta, float DeltaSeconds)
{
	const FVector2D Target(FMath::Clamp(AimDelta.Yaw / 18.0, -1.0, 1.0),
		FMath::Clamp(AimDelta.Pitch / 14.0, -1.0, 1.0));
	// 프레임률과 무관하게 힘을 주고 풀며, 드론이 목표 방향을 따라잡으면 중립으로 돌아온다.
	const float Alpha = 1.0f - FMath::Exp(-8.0f * FMath::Max(DeltaSeconds, 0.0f));
	SteeringPose = FMath::Lerp(SteeringPose, Target, Alpha);
}

void UTerRideAimComponent::GetSteeringPose(UAnimInstance* Animation, bool& bActive, float& Yaw, float& Pitch)
{
	const AActor* Owner = Animation ? Animation->GetOwningActor() : nullptr;
	const UTerRideAimComponent* Ride = Owner ? Owner->FindComponentByClass<UTerRideAimComponent>() : nullptr;
	bActive = Ride && Ride->bRiding && Ride->bSteering && !Ride->bThrowing;
	Yaw = bActive ? Ride->SteeringPose.X : 0.0f;
	Pitch = bActive ? Ride->SteeringPose.Y : 0.0f;
}
