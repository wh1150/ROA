#include "Camera/TerCameraMode_SugetAim.h"

#include "GameFramework/Pawn.h"
#include "Player/TerPlayerController.h"

UTerCameraMode_SugetAim::UTerCameraMode_SugetAim()
{
	AcceptedEffectTypes.Reset();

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

FRotator UTerCameraMode_SugetAim::ComputeViewRotation(const FVector& PivotLocation, float BaseArmLength, float DeltaTime)
{
	FRotator Rotation = Super::ComputeViewRotation(PivotLocation, BaseArmLength, DeltaTime);
	const APawn* Pawn = Cast<APawn>(GetTargetActor());
	const ATerPlayerController* Player = Pawn ? Cast<ATerPlayerController>(Pawn->GetController()) : nullptr;
	FVector TargetLocation;
	if (!Player || !Player->GetSugetHeldAimLocation(TargetLocation)) return Rotation;
	// Center the held world point or boss lock-on point without changing the aim zoom.
	const FVector Offset = TargetLocation - PivotLocation;
	const double HorizontalDistance = Offset.Size2D();
	const double RightOffset = CurrentProfile.CameraRightOffset;
	const double UpOffset = CurrentProfile.CameraUpOffset;
	if (HorizontalDistance <= FMath::Abs(RightOffset)) return Rotation;
	const double ForwardDistance = FMath::Sqrt(Offset.SizeSquared2D() - FMath::Square(RightOffset));
	const double PitchDistance = FMath::Sqrt(FMath::Square(ForwardDistance) + FMath::Square(Offset.Z));
	if (PitchDistance <= FMath::Abs(UpOffset)) return Rotation;
	Rotation.Yaw = FMath::RadiansToDegrees(FMath::Atan2(Offset.Y, Offset.X) - FMath::Asin(RightOffset / HorizontalDistance));
	Rotation.Pitch = FMath::ClampAngle(FMath::RadiansToDegrees(FMath::Atan2(Offset.Z, ForwardDistance) -
		FMath::Asin(UpOffset / PitchDistance)), ViewPitchMin, ViewPitchMax);
	Rotation.Roll = 0.0f;
	return Rotation;
}
