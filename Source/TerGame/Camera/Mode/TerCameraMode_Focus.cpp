#include "Camera/Mode/TerCameraMode_Focus.h"

#include "Camera/TerCameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

FTerFocusCameraProfile FTerFocusCameraProfile::Lerp(const FTerFocusCameraProfile& A, const FTerFocusCameraProfile& B, float Alpha)
{
	FTerFocusCameraProfile Result = B;
	Result.OrbitYaw = A.OrbitYaw + FMath::FindDeltaAngleDegrees(A.OrbitYaw, B.OrbitYaw) * Alpha;
	Result.OrbitPitch = FMath::Lerp(A.OrbitPitch, B.OrbitPitch, Alpha);
	Result.OrbitDistance = FMath::Lerp(A.OrbitDistance, B.OrbitDistance, Alpha);
	Result.FieldOfView = FMath::Lerp(A.FieldOfView, B.FieldOfView, Alpha);
	return Result;
}

bool UTerCameraMode_Focus::HasProfile(FGameplayTag ProfileTag) const
{
	return Profiles.Contains(ProfileTag);
}

UTerCameraMode_Focus::UTerCameraMode_Focus()
{
	CurrentProfile = DefaultProfile;
}

void UTerCameraMode_Focus::OnActivation()
{
	Super::OnActivation();

	CaptureControlRotation();
	bRequestContextInitialized = false;
	bProfileInitialized = false;
	bFocusPointInitialized = false;
	bSocketLagInitialized = false;
}

void UTerCameraMode_Focus::ResetAfterTeleport()
{
	Super::ResetAfterTeleport();
	CaptureControlRotation();
	bRequestContextInitialized = false;
	bProfileInitialized = false;
	bFocusPointInitialized = false;
	bSocketLagInitialized = false;
}

bool UTerCameraMode_Focus::IsProfilePresentationComplete(FGameplayTag ProfileTag) const
{
	return bProfileInitialized && ActiveProfileTag == ProfileTag && ProfileBlendAlpha >= 1.0f;
}

void UTerCameraMode_Focus::UpdateView(float DeltaTime)
{
	const float PreviousCapturedTargetYaw = CapturedTargetYaw;
	const ERequestContextChange RequestContextChange = UpdateRequestContext();
	const bool bRequestChanged = RequestContextChange != ERequestContextChange::None;
	if (RequestContextChange == ERequestContextChange::RequestIdChanged)
	{
		CaptureControlRotation();
	}

	const FTerFocusCameraProfile& TargetProfile = ResolveProfile(RequestContext.ProfileTag);
	AActor* FocusTarget = ResolveFocusTarget();
	const bool bProfileChanged = bProfileInitialized && RequestContext.ProfileTag != ActiveProfileTag;

	if (!bProfileInitialized)
	{
		bProfileInitialized = true;
		ActiveProfileTag = RequestContext.ProfileTag;
		CurrentProfile = TargetProfile;
		ProfileBlendAlpha = 1.0f;
	}
	else if (bRequestChanged || bProfileChanged)
	{
		ActiveProfileTag = RequestContext.ProfileTag;
		BlendFromProfile = CurrentProfile;
		BlendFromPlacementRule = CurrentProfile.PlacementRule;
		BlendFromCameraLocation = View.Location;
		BlendFromCameraRotation = View.Rotation;
		if (bRequestChanged)
		{
			const float PreviousAbsoluteOrbitYaw = PreviousCapturedTargetYaw + CurrentProfile.OrbitYaw;
			BlendFromProfile.OrbitYaw = FMath::FindDeltaAngleDegrees(CapturedTargetYaw, PreviousAbsoluteOrbitYaw);
		}
		BlendFromFocusPoint = CurrentFocusPoint;
		ProfileBlendAlpha = 0.0f;
	}

	if (bRequestChanged || bProfileChanged)
	{
		bSocketLagInitialized = false;
	}

	const FVector TargetFocusPoint = ResolveProfileFocusPoint(TargetProfile, FocusTarget, DeltaTime);
	if (!bFocusPointInitialized)
	{
		bFocusPointInitialized = true;
		CurrentFocusPoint = TargetFocusPoint;
		BlendFromFocusPoint = TargetFocusPoint;
	}

	if (ProfileBlendAlpha < 1.0f)
	{
		ProfileBlendAlpha = (TargetProfile.BlendTime > 0.0f)
			? FMath::Min(ProfileBlendAlpha + (DeltaTime / TargetProfile.BlendTime), 1.0f)
			: 1.0f;
		const float ProfileBlendWeight = FMath::InterpEaseInOut(0.0f, 1.0f, ProfileBlendAlpha, 2.0f);
		CurrentProfile = FTerFocusCameraProfile::Lerp(BlendFromProfile, TargetProfile, ProfileBlendWeight);
		CurrentFocusPoint = FMath::Lerp(BlendFromFocusPoint, TargetFocusPoint, ProfileBlendWeight);
	}
	else
	{
		CurrentProfile = TargetProfile;
		CurrentFocusPoint = TargetFocusPoint;
	}

	const FRotator OrbitRotation(
		FMath::Clamp(CurrentProfile.OrbitPitch, -89.9f, 89.9f),
		CapturedTargetYaw + CurrentProfile.OrbitYaw,
		0.0f);
	const AActor* AnchorActor = RequestContext.AnchorActor.Get();
	const bool bUseAnchor = CurrentProfile.PlacementRule == ETerFocusPlacementRule::Anchor && AnchorActor;
	FVector AnchorLocation = FVector::ZeroVector;
	FRotator AnchorRotation = FRotator::ZeroRotator;
	if (bUseAnchor)
	{
		AnchorActor->GetActorEyesViewPoint(AnchorLocation, AnchorRotation);
	}
	const FVector DesiredLocation = bUseAnchor
		? AnchorLocation
		: CurrentFocusPoint + OrbitRotation.Vector() * FMath::Max(0.0f, CurrentProfile.OrbitDistance);
	const FVector ResolvedLocation = ResolveCameraCollision(
		CurrentFocusPoint,
		DesiredLocation,
		DeltaTime,
		CurrentProfile.bEnableCollision,
		CollisionSweepRadius,
		CollisionRecoveryInterpSpeed,
		FocusTarget);

	const bool bBlendAnchoredPlacement = ProfileBlendAlpha < 1.0f &&
		(BlendFromPlacementRule == ETerFocusPlacementRule::Anchor || TargetProfile.PlacementRule == ETerFocusPlacementRule::Anchor);
	const float ProfileBlendWeight = FMath::InterpEaseInOut(0.0f, 1.0f, ProfileBlendAlpha, 2.0f);
	View.Location = bBlendAnchoredPlacement
		? FMath::Lerp(BlendFromCameraLocation, ResolvedLocation, ProfileBlendWeight)
		: ResolvedLocation;

	const FVector LookDirection = CurrentFocusPoint - View.Location;
	FRotator DesiredRotation = bUseAnchor && CurrentProfile.RotationRule == ETerFocusRotationRule::AnchorRotation
		? AnchorRotation
		: (LookDirection.IsNearlyZero() ? (-OrbitRotation.Vector()).Rotation() : LookDirection.Rotation());
	if (bBlendAnchoredPlacement)
	{
		const FRotator RotationDelta = (DesiredRotation - BlendFromCameraRotation).GetNormalized();
		DesiredRotation = BlendFromCameraRotation + RotationDelta * ProfileBlendWeight;
	}

	View.Rotation = DesiredRotation;
	View.ControlRotation = bUseAnchor ? FRotator(0.0f, DesiredRotation.Yaw, 0.0f) : CapturedControlRotation;
	View.FieldOfView = CurrentProfile.FieldOfView;
	View.bPreserveMovementReferenceYaw = bUseAnchor ||
		(ProfileBlendAlpha < 1.0f && BlendFromPlacementRule == ETerFocusPlacementRule::Anchor);
}

UTerCameraMode_Focus::ERequestContextChange UTerCameraMode_Focus::UpdateRequestContext()
{
	const FTerCameraRequest* WinningRequest = GetTerCameraComponent()->GetWinningRequestForMode(GetClass());
	if (!WinningRequest)
	{
		if (GetTerCameraComponent()->GetDefaultCameraModeClass() == GetClass())
		{
			RequestContext.ProfileTag = GetTerCameraComponent()->GetProfileTagForMode(GetClass());
		}

		if (bRequestContextInitialized)
		{
			// Preserve the last value context while this mode blends out after its request is removed.
			return ERequestContextChange::None;
		}

		bRequestContextInitialized = true;
		RequestContext = FRequestContext();
		RequestContext.ProfileTag = GetTerCameraComponent()->GetProfileTagForMode(GetClass());
		if (const AActor* CameraOwner = GetTargetActor())
		{
			CapturedTargetYaw = CameraOwner->GetActorRotation().Yaw;
		}
		return ERequestContextChange::Initialized;
	}

	const bool bRequestIdChanged = !bRequestContextInitialized || WinningRequest->Id != RequestContext.Id;
	const bool bTargetChanged = bRequestContextInitialized && WinningRequest->TargetActor != RequestContext.TargetActor;
	const bool bAnchorChanged = bRequestContextInitialized && WinningRequest->AnchorActor != RequestContext.AnchorActor;
	bRequestContextInitialized = true;
	RequestContext.Id = WinningRequest->Id;
	RequestContext.ProfileTag = GetTerCameraComponent()->GetProfileTagForMode(GetClass());
	RequestContext.TargetActor = WinningRequest->TargetActor;
	RequestContext.AnchorActor = WinningRequest->AnchorActor;
	RequestContext.bTargetWasProvided = !WinningRequest->TargetActor.IsExplicitlyNull();

	if (bRequestIdChanged || bTargetChanged)
	{
		const AActor* YawTarget = RequestContext.bTargetWasProvided ? RequestContext.TargetActor.Get() : GetTargetActor();
		if (!YawTarget && !bFocusPointInitialized)
		{
			YawTarget = GetTargetActor();
		}
		if (YawTarget)
		{
			CapturedTargetYaw = YawTarget->GetActorRotation().Yaw;
		}
	}

	if (bRequestIdChanged)
	{
		return ERequestContextChange::RequestIdChanged;
	}

	if (bTargetChanged)
	{
		return ERequestContextChange::TargetChanged;
	}

	return bAnchorChanged ? ERequestContextChange::AnchorChanged : ERequestContextChange::None;
}

AActor* UTerCameraMode_Focus::ResolveFocusTarget() const
{
	if (!RequestContext.bTargetWasProvided || (!RequestContext.TargetActor.IsValid() && !bFocusPointInitialized))
	{
		return GetTargetActor();
	}

	return RequestContext.TargetActor.Get();
}

FVector UTerCameraMode_Focus::ResolveProfileFocusPoint(const FTerFocusCameraProfile& Profile, AActor* FocusTarget, float DeltaTime)
{
	if (!FocusTarget)
	{
		return bFocusPointInitialized ? CurrentFocusPoint : FVector::ZeroVector;
	}

	const FVector TargetFocusPoint = ResolveTargetFocusPoint(Profile, *FocusTarget, DeltaTime);
	if (Profile.OwnerFocusWeight <= 0.0f)
	{
		return TargetFocusPoint;
	}

	const AActor* CameraOwner = GetTargetActor();
	if (!CameraOwner || CameraOwner == FocusTarget)
	{
		return TargetFocusPoint;
	}

	FVector OwnerFocusPoint;
	if (Profile.OwnerFocusPointSource != ETerFocusPointSource::Socket ||
		!TryResolveSocketLocation(CameraOwner, Profile.OwnerSocketName, OwnerFocusPoint))
	{
		OwnerFocusPoint = CameraOwner->GetActorTransform().TransformPosition(Profile.OwnerLocalOffset);
	}

	const float OwnerWeight = FMath::Clamp(Profile.OwnerFocusWeight, 0.0f, 1.0f);
	return FMath::Lerp(TargetFocusPoint, OwnerFocusPoint, OwnerWeight);
}

FVector UTerCameraMode_Focus::ResolveTargetFocusPoint(
	const FTerFocusCameraProfile& Profile, const AActor& FocusTarget, float DeltaTime)
{
	if (Profile.FocusPointSource == ETerFocusPointSource::Socket)
	{
		FVector SocketLocation;
		if (TryResolveSocketLocation(&FocusTarget, Profile.TargetSocketName, SocketLocation))
		{
			if (bResetInterpolation || !bSocketLagInitialized || Profile.SocketLocationLagSpeed <= 0.0f)
			{
				LaggedSocketWorldLocation = SocketLocation;
			}
			else
			{
				LaggedSocketWorldLocation = FMath::VInterpTo(
					LaggedSocketWorldLocation,
					SocketLocation,
					DeltaTime,
					Profile.SocketLocationLagSpeed);
			}

			bSocketLagInitialized = true;
			return LaggedSocketWorldLocation;
		}
	}

	return FocusTarget.GetActorTransform().TransformPosition(Profile.TargetLocalOffset);
}

bool UTerCameraMode_Focus::TryResolveSocketLocation(const AActor* FocusTarget, FName SocketName, FVector& OutLocation) const
{
	if (!FocusTarget || SocketName.IsNone())
	{
		return false;
	}

	if (const ACharacter* Character = Cast<ACharacter>(FocusTarget))
	{
		if (const USkeletalMeshComponent* Mesh = Character->GetMesh(); Mesh && Mesh->DoesSocketExist(SocketName))
		{
			OutLocation = Mesh->GetSocketLocation(SocketName);
			return true;
		}
	}

	if (const USkeletalMeshComponent* Mesh = FocusTarget->FindComponentByClass<USkeletalMeshComponent>(); Mesh && Mesh->DoesSocketExist(SocketName))
	{
		OutLocation = Mesh->GetSocketLocation(SocketName);
		return true;
	}

	if (const USceneComponent* RootComponent = FocusTarget->GetRootComponent(); RootComponent && RootComponent->DoesSocketExist(SocketName))
	{
		OutLocation = RootComponent->GetSocketLocation(SocketName);
		return true;
	}

	return false;
}

const FTerFocusCameraProfile& UTerCameraMode_Focus::ResolveProfile(const FGameplayTag& ProfileTag) const
{
	if (ProfileTag.IsValid())
	{
		if (const FTerFocusCameraProfile* Profile = Profiles.Find(ProfileTag))
		{
			return *Profile;
		}
	}

	return DefaultProfile;
}

void UTerCameraMode_Focus::CaptureControlRotation()
{
	CapturedControlRotation = GetPivotRotation();

	if (const APawn* CameraPawn = Cast<APawn>(GetTargetActor()))
	{
		if (const AController* Controller = CameraPawn->GetController())
		{
			CapturedControlRotation = Controller->GetControlRotation();
		}
	}
}

void UTerCameraMode_Focus::ApplySpatialTransition(const FTransform& Transform)
{
	Super::ApplySpatialTransition(Transform);
	const double Yaw = Transform.Rotator().Yaw;
	CapturedTargetYaw = FRotator::NormalizeAxis(CapturedTargetYaw + Yaw);
	CapturedControlRotation.Yaw = FRotator::NormalizeAxis(CapturedControlRotation.Yaw + Yaw);
	CurrentFocusPoint = Transform.TransformPosition(CurrentFocusPoint);
	BlendFromFocusPoint = Transform.TransformPosition(BlendFromFocusPoint);
	LaggedSocketWorldLocation = Transform.TransformPosition(LaggedSocketWorldLocation);
	BlendFromCameraLocation = Transform.TransformPosition(BlendFromCameraLocation);
	BlendFromCameraRotation.Yaw = FRotator::NormalizeAxis(BlendFromCameraRotation.Yaw + Yaw);
}
