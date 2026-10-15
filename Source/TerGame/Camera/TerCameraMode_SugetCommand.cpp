#include "Camera/TerCameraMode_SugetCommand.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/TerCameraMode_SugetAim.h"
#include "GameFramework/Pawn.h"
#include "Player/TerPlayerController.h"

UTerCameraMode_SugetCommand::UTerCameraMode_SugetCommand()
{
	// Midpoint of the original entry (0.22s) and authored shoulder return (1.50s).
	BlendTime = 0.86f;
}

void UTerCameraMode_SugetCommand::OnActivation()
{
	Super::OnActivation();
	const APawn* Pawn = Cast<APawn>(GetTargetActor());
	const ATerPlayerController* Player = Pawn ? Cast<ATerPlayerController>(Pawn->GetController()) : nullptr;
	if (!Player) return;
	CapturedRequestId = Player->GetSugetCommandCameraRequestId();
	// Each press starts a new lock at the currently displayed camera position.
	FVector CameraLocation;
	FRotator CameraRotation;
	Player->GetPlayerViewPoint(CameraLocation, CameraRotation);
	CameraOffsetFromPivot = CameraLocation - GetPivotLocation();
	FieldOfView = GetTerCameraComponent()->GetFieldOfViewWithoutSpeedOffset();
	FHitResult Hit;
	if (Player->GetSugetPingAimHit(Hit)) AimLocation = Hit.ImpactPoint;
	SourceAimYaw = (AimLocation - GetPivotLocation()).Rotation().Yaw;
}

FVector UTerCameraMode_SugetCommand::GetPivotLocation() const
{
	return Super::GetPivotLocation() + FVector::UpVector * UTerCameraMode_SugetAim::AimHeightOffset;
}

void UTerCameraMode_SugetCommand::UpdateView(float DeltaTime)
{
	const APawn* Pawn = Cast<APawn>(GetTargetActor());
	const ATerPlayerController* Player = Pawn ? Cast<ATerPlayerController>(Pawn->GetController()) : nullptr;
	// A quick reopen can reuse an instance still blending out in the camera stack.
	if (Player && Player->GetSugetCommandCameraRequestId() != INDEX_NONE &&
		Player->GetSugetCommandCameraRequestId() != CapturedRequestId) OnActivation();
	const FVector PivotLocation = GetPivotLocation();
	const FRotator TargetRotation = (AimLocation - PivotLocation).Rotation();
	const FQuat OrbitRotation(FVector::UpVector,
		FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(SourceAimYaw, TargetRotation.Yaw)));
	const FVector DesiredLocation = PivotLocation + OrbitRotation.RotateVector(CameraOffsetFromPivot);
	View.Location = ResolveCameraCollision(PivotLocation, DesiredLocation, DeltaTime, true, 10.0f, 6.67f);
	// Keep the saved aim centered; opening the side wheel adds no lateral framing shift.
	View.Rotation = (AimLocation - View.Location).Rotation();
	// Movement follows the locked target.
	// A/D therefore remain tangent to the target instead of following the initial world direction.
	View.ControlRotation = FRotator(View.Rotation.Pitch, TargetRotation.Yaw, 0.0);
	View.FieldOfView = FieldOfView;
}
