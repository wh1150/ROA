#include "Camera/TerCameraMode_Shoulder.h"

#include "Camera/TerCameraComponent.h"

FTerShoulderCameraProfile FTerShoulderCameraProfile::Lerp(const FTerShoulderCameraProfile& A, const FTerShoulderCameraProfile& B, float Alpha)
{
	FTerShoulderCameraProfile Result = B;
	Result.ArmLength = FMath::Lerp(A.ArmLength, B.ArmLength, Alpha);
	Result.SocketOffset = FMath::Lerp(A.SocketOffset, B.SocketOffset, Alpha);
	Result.TargetOffset = FMath::Lerp(A.TargetOffset, B.TargetOffset, Alpha);
	Result.FieldOfView = FMath::Lerp(A.FieldOfView, B.FieldOfView, Alpha);
	Result.LocationLagSpeed = FMath::Lerp(A.LocationLagSpeed, B.LocationLagSpeed, Alpha);
	return Result;
}

UTerCameraMode_Shoulder::UTerCameraMode_Shoulder()
{
	CurrentProfile = DefaultProfile;
}

void UTerCameraMode_Shoulder::OnActivation()
{
	Super::OnActivation();

	// Re-entering the stack starts from the requested profile instead of blending from a stale one.
	bProfileInitialized = false;
}

void UTerCameraMode_Shoulder::UpdateView(float DeltaTime)
{
	UpdateProfile(DeltaTime);

	const FVector PivotLocation = GetLaggedPivotLocation(DeltaTime) + CurrentProfile.TargetOffset;
	const FRotator ViewRotation = ComputeViewRotation(PivotLocation, DeltaTime);

	View.Rotation = ViewRotation;
	View.ControlRotation = ViewRotation;
	View.Location = PivotLocation - (ViewRotation.Vector() * CurrentProfile.ArmLength) + ViewRotation.RotateVector(CurrentProfile.SocketOffset);
	View.FieldOfView = CurrentProfile.FieldOfView;
}

FRotator UTerCameraMode_Shoulder::ComputeViewRotation(const FVector& PivotLocation, float DeltaTime)
{
	FRotator PivotRotation = GetPivotRotation();
	PivotRotation.Pitch = FMath::ClampAngle(PivotRotation.Pitch, ViewPitchMin, ViewPitchMax);
	return PivotRotation;
}

FVector UTerCameraMode_Shoulder::GetLaggedPivotLocation(float DeltaTime)
{
	const FVector PivotLocation = GetPivotLocation();

	if (bResetInterpolation || CurrentProfile.LocationLagSpeed <= 0.0f)
	{
		LaggedPivotLocation = PivotLocation;
	}
	else
	{
		LaggedPivotLocation = FMath::VInterpTo(LaggedPivotLocation, PivotLocation, DeltaTime, CurrentProfile.LocationLagSpeed);
	}

	return LaggedPivotLocation;
}

void UTerCameraMode_Shoulder::UpdateProfile(float DeltaTime)
{
	const FGameplayTag RequestedProfileTag = GetTerCameraComponent()->GetProfileTagForMode(GetClass());
	const FTerShoulderCameraProfile& TargetProfile = ResolveProfile(RequestedProfileTag);

	if (!bProfileInitialized)
	{
		bProfileInitialized = true;
		ActiveProfileTag = RequestedProfileTag;
		CurrentProfile = TargetProfile;
		ProfileBlendAlpha = 1.0f;
		return;
	}

	if (RequestedProfileTag != ActiveProfileTag)
	{
		ActiveProfileTag = RequestedProfileTag;
		BlendFromProfile = CurrentProfile;
		ProfileBlendAlpha = 0.0f;
	}

	if (ProfileBlendAlpha < 1.0f)
	{
		ProfileBlendAlpha = (TargetProfile.BlendTime > 0.0f) ? FMath::Min(ProfileBlendAlpha + (DeltaTime / TargetProfile.BlendTime), 1.0f) : 1.0f;
		CurrentProfile = FTerShoulderCameraProfile::Lerp(BlendFromProfile, TargetProfile, FMath::InterpEaseInOut(0.0f, 1.0f, ProfileBlendAlpha, 2.0f));
	}
	else
	{
		// Follows live edits to the target profile once the blend has finished.
		CurrentProfile = TargetProfile;
	}
}

const FTerShoulderCameraProfile& UTerCameraMode_Shoulder::ResolveProfile(const FGameplayTag& ProfileTag) const
{
	if (ProfileTag.IsValid())
	{
		if (const FTerShoulderCameraProfile* Profile = Profiles.Find(ProfileTag))
		{
			return *Profile;
		}
	}

	return DefaultProfile;
}
