#include "Camera/TerCameraMode_SugetAim.h"

#include "Engine/World.h"

UTerCameraMode_SugetAim::UTerCameraMode_SugetAim()
{
	DefaultProfile.ArmLength = 180.0f;
	DefaultProfile.SocketOffset = FVector(0.0f, 45.0f, 10.0f);
	DefaultProfile.TargetOffset = FVector::ZeroVector;
	DefaultProfile.FieldOfView = 55.0f;
	DefaultProfile.LocationLagSpeed = 0.0f;
	BlendTime = 0.25f;
}

void UTerCameraMode_SugetAim::UpdateView(float DeltaTime)
{
	Super::UpdateView(DeltaTime);
	// Keep the close camera on the character's side of walls.
	FHitResult Hit;
	const FVector Pivot = GetPivotLocation() + CurrentProfile.TargetOffset;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SugetAimCamera), false, GetTargetActor());
	if (GetWorld()->SweepSingleByChannel(Hit, Pivot, View.Location, FQuat::Identity,
		ECC_Camera, FCollisionShape::MakeSphere(10.0f), Params))
	{
		View.Location = Hit.Location;
	}
}
