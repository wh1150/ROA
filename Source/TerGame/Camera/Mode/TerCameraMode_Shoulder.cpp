#include "Camera/Mode/TerCameraMode_Shoulder.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/TerCameraTags.h"

FTerShoulderCameraProfile FTerShoulderCameraProfile::Lerp(const FTerShoulderCameraProfile& A, const FTerShoulderCameraProfile& B, float Alpha)
{
	FTerShoulderCameraProfile Result = B;
	Result.ArmLength = FMath::Lerp(A.ArmLength, B.ArmLength, Alpha);
	Result.CameraRightOffset = FMath::Lerp(A.CameraRightOffset, B.CameraRightOffset, Alpha);
	Result.CameraUpOffset = FMath::Lerp(A.CameraUpOffset, B.CameraUpOffset, Alpha);
	Result.PivotHeightOffset = FMath::Lerp(A.PivotHeightOffset, B.PivotHeightOffset, Alpha);
	Result.FieldOfView = FMath::Lerp(A.FieldOfView, B.FieldOfView, Alpha);
	Result.LocationLagSpeed = FMath::Lerp(A.LocationLagSpeed, B.LocationLagSpeed, Alpha);
	// Blend effective speeds so the inheritance sentinel never becomes a transition speed.
	const float VerticalSpeedA = A.VerticalLocationLagSpeed < 0.0f ? A.LocationLagSpeed : A.VerticalLocationLagSpeed;
	const float VerticalSpeedB = B.VerticalLocationLagSpeed < 0.0f ? B.LocationLagSpeed : B.VerticalLocationLagSpeed;
	Result.VerticalLocationLagSpeed = FMath::Lerp(VerticalSpeedA, VerticalSpeedB, Alpha);
	return Result;
}

bool UTerCameraMode_Shoulder::HasProfile(FGameplayTag ProfileTag) const
{
	return Profiles.Contains(ProfileTag);
}

UTerCameraMode_Shoulder::UTerCameraMode_Shoulder()
{
	AcceptedEffectTypes.AddTag(TerCameraTags::EffectType_Offset);
	AcceptedEffectTypes.AddTag(TerCameraTags::EffectType_Align);
	CurrentProfile = DefaultProfile;
}

void UTerCameraMode_Shoulder::OnActivation()
{
	Super::OnActivation();

	// Re-entering the stack starts from the requested profile instead of blending from a stale one.
	bProfileInitialized = false;
}

bool UTerCameraMode_Shoulder::IsProfilePresentationComplete(FGameplayTag ProfileTag) const
{
	return bProfileInitialized && ActiveProfileTag == ProfileTag && ProfileBlendAlpha >= 1.0f;
}

void UTerCameraMode_Shoulder::UpdateView(float DeltaTime)
{
	// Fixed D7 order: profile -> base distance -> rotation -> final distance/location -> collision.
	UpdateProfile(DeltaTime);

	const float BaseArmLength = ComputeBaseArmLength(DeltaTime);
	const FVector PlayerPivot = GetLaggedPivotLocation(DeltaTime) + FVector::UpVector * CurrentProfile.PivotHeightOffset;
	const FVector PivotLocation = ComputeCameraPivotLocation(PlayerPivot, DeltaTime);
	const FRotator ViewRotation = ComputeViewRotation(PivotLocation, BaseArmLength, DeltaTime);
	const float FinalArmLength = ComputeFinalArmLength(PivotLocation, ViewRotation, BaseArmLength, DeltaTime);
	const FVector ViewSpaceOffset(0.0f, CurrentProfile.CameraRightOffset, CurrentProfile.CameraUpOffset);
	const FVector DesiredLocation = PivotLocation
		- ViewRotation.Vector() * FMath::Max(0.0f, FinalArmLength)
		+ ViewRotation.RotateVector(ViewSpaceOffset);

	View.Rotation = ViewRotation;
	View.ControlRotation = ViewRotation;
	View.Location = ResolveCameraCollision(
		PlayerPivot,
		DesiredLocation,
		DeltaTime,
		true,
		CollisionSweepRadius,
		CollisionRecoveryInterpSpeed);
	View.FieldOfView = CurrentProfile.FieldOfView;
}

float UTerCameraMode_Shoulder::ComputeBaseArmLength(float)
{
	const float ZoomMultiplier = bApplyUserZoom ? GetTerCameraComponent()->GetZoomArmLengthMultiplier() : 1.0f;
	return CurrentProfile.ArmLength * ZoomMultiplier;
}

FVector UTerCameraMode_Shoulder::ComputeCameraPivotLocation(const FVector& PlayerPivot, float)
{
	return PlayerPivot;
}

FRotator UTerCameraMode_Shoulder::ComputeViewRotation(const FVector& PivotLocation, float BaseArmLength, float DeltaTime)
{
	FRotator PivotRotation = GetPivotRotation();
	PivotRotation.Pitch = FMath::ClampAngle(PivotRotation.Pitch, ViewPitchMin, ViewPitchMax);
	return PivotRotation;
}

float UTerCameraMode_Shoulder::ComputeFinalArmLength(
	const FVector&,
	const FRotator&,
	float BaseArmLength,
	float)
{
	return BaseArmLength;
}

FVector UTerCameraMode_Shoulder::GetLaggedPivotLocation(float DeltaTime)
{
	const FVector PivotLocation = GetPivotLocation();

	if (bResetInterpolation)
	{
		LaggedPivotLocation = PivotLocation;
	}
	else
	{
		const float VerticalSpeed = CurrentProfile.VerticalLocationLagSpeed < 0.0f
			? CurrentProfile.LocationLagSpeed : CurrentProfile.VerticalLocationLagSpeed;
		const FVector HorizontalTarget(PivotLocation.X, PivotLocation.Y, LaggedPivotLocation.Z);
		LaggedPivotLocation = CurrentProfile.LocationLagSpeed <= 0.0f
			? HorizontalTarget
			: FMath::VInterpTo(LaggedPivotLocation, HorizontalTarget, DeltaTime, CurrentProfile.LocationLagSpeed);
		LaggedPivotLocation.Z = VerticalSpeed <= 0.0f
			? PivotLocation.Z
			: FMath::FInterpTo(LaggedPivotLocation.Z, PivotLocation.Z, DeltaTime, VerticalSpeed);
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

void UTerCameraMode_Shoulder::ApplySpatialTransition(const FTransform& Transform)
{
	Super::ApplySpatialTransition(Transform);
	LaggedPivotLocation = Transform.TransformPosition(LaggedPivotLocation);
}
