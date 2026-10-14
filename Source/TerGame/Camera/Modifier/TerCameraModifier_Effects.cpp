#include "Camera/Modifier/TerCameraModifier_Effects.h"

#include "Camera/TerCameraCollision.h"
#include "Camera/TerCameraTags.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCameraModifier_Effects)

UTerCameraModifier_Effects::UTerCameraModifier_Effects(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Engine camera-shake modifier keeps its default 127 priority, so effects establish the base first.
	Priority = 100;
}

void UTerCameraModifier_Effects::SetEffectSet(const UTerCameraEffectSet* InEffectSet)
{
	if (EffectSet != InEffectSet)
	{
		ClearEffects();
		EffectSet = InEffectSet;
	}
}

bool UTerCameraModifier_Effects::PlayEffect(const FGameplayTag EffectTag, AActor* Instigator)
{
	if (!EffectSet)
	{
		return false;
	}

	float Duration = 0.0f;
	if (const FTerCameraFieldOfViewEffect* FieldOfViewEffect = EffectSet->FindFieldOfViewEffect(EffectTag))
	{
		Duration = EffectSet->ResolveDuration(*FieldOfViewEffect);
	}
	else if (const FTerCameraEmphasisZoomEffect* ZoomEffect = EffectSet->FindZoomEffect(EffectTag))
	{
		Duration = EffectSet->ResolveDuration(*ZoomEffect);
	}
	else
	{
		return false;
	}

	if (!Runtime.Play(EffectTag, Duration))
	{
		return false;
	}

	EffectInstigators.FindOrAdd(EffectTag) = Instigator;
	return true;
}

void UTerCameraModifier_Effects::ClearEffects()
{
	Runtime.Clear();
	EffectInstigators.Reset();
}

void UTerCameraModifier_Effects::SetCinematicBlocked(const bool bBlocked)
{
	Runtime.SetBlocked(bBlocked);
	if (bBlocked)
	{
		EffectInstigators.Reset();
	}
}

bool UTerCameraModifier_Effects::ModifyCamera(const float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	if (!EffectSet || Runtime.IsBlocked())
	{
		return false;
	}

	TArray<FGameplayTag> ActiveTags;
	Runtime.GetActiveTags(ActiveTags);
	if (ActiveTags.IsEmpty())
	{
		return false;
	}

	const FVector BaseLocation = InOutPOV.Location;
	const FRotator BaseRotation = InOutPOV.Rotation;
	const FQuat BaseRotationQuat = BaseRotation.Quaternion();
	float TotalFieldOfViewOffset = 0.0f;
	float TotalDollyDistance = 0.0f;
	FQuat TotalDeltaQuat = FQuat::Identity;
	float BackwardSweepRadius = 0.0f;
	TArray<const AActor*, TInlineAllocator<4>> IgnoredActors;

	if (const APlayerController* PlayerController = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr)
	{
		IgnoredActors.Add(PlayerController->GetPawn());
	}

	for (const FGameplayTag EffectTag : ActiveTags)
	{
		const float ElapsedTime = Runtime.GetElapsedTime(EffectTag);
		if (const FTerCameraFieldOfViewEffect* Effect = EffectSet->FindFieldOfViewEffect(EffectTag))
		{
			const float Duration = EffectSet->ResolveDuration(*Effect);
			TotalFieldOfViewOffset += UTerCameraEffectSet::EvaluateCurve(
				Effect->Curve,
				ElapsedTime,
				Duration) * Effect->Strength;
			continue;
		}

		const FTerCameraEmphasisZoomEffect* Zoom = EffectSet->FindZoomEffect(EffectTag);
		if (!Zoom)
		{
			continue;
		}

		const float Duration = EffectSet->ResolveDuration(*Zoom);
		TotalDollyDistance += UTerCameraEffectSet::EvaluateCurve(Zoom->DollyCurve, ElapsedTime, Duration)
			* Zoom->DollyDistance;
		BackwardSweepRadius = FMath::Max(BackwardSweepRadius, Zoom->CollisionSweepRadius);

		AActor* Instigator = EffectInstigators.FindRef(EffectTag).Get();
		if (!Instigator)
		{
			continue;
		}

		IgnoredActors.AddUnique(Instigator);
		const FVector ToTarget = Instigator->GetActorLocation() - BaseLocation;
		if (ToTarget.IsNearlyZero())
		{
			continue;
		}

		const FQuat TargetRotationQuat = ToTarget.Rotation().Quaternion();
		const float FullAngleRadians = BaseRotationQuat.AngularDistance(TargetRotationQuat);
		const float RotationWeight = FMath::Clamp(
			UTerCameraEffectSet::EvaluateCurve(Zoom->RotationWeightCurve, ElapsedTime, Duration),
			0.0f,
			1.0f);
		const float MaximumAngleRadians = FMath::DegreesToRadians(FMath::Max(0.0f, Zoom->MaxRotationAngle));
		const float MaximumAlpha = FullAngleRadians > UE_SMALL_NUMBER
			? FMath::Min(1.0f, MaximumAngleRadians / FullAngleRadians)
			: 0.0f;
		const FQuat EffectRotationQuat = FQuat::Slerp(BaseRotationQuat, TargetRotationQuat, RotationWeight * MaximumAlpha);
		const FQuat DeltaQuat = EffectRotationQuat * BaseRotationQuat.Inverse();
		TotalDeltaQuat = DeltaQuat * TotalDeltaQuat;
	}

	InOutPOV.Rotation = (TotalDeltaQuat * BaseRotationQuat).Rotator();
	const FVector DesiredLocation = BaseLocation + BaseRotation.Vector() * TotalDollyDistance;
	if (TotalDollyDistance < 0.0f)
	{
		const float SweepFraction = TerCameraCollision::SweepSegment(
			GetWorld(),
			BaseLocation,
			DesiredLocation,
			BackwardSweepRadius,
			IgnoredActors);
		InOutPOV.Location = FMath::Lerp(BaseLocation, DesiredLocation, SweepFraction);
	}
	else
	{
		InOutPOV.Location = DesiredLocation;
	}

	InOutPOV.FOV = FTerCameraEffectRuntime::ClampFieldOfView(
		InOutPOV.FOV,
		TotalFieldOfViewOffset,
		EffectSet->MinimumFieldOfView,
		EffectSet->MaximumFieldOfView);

	Runtime.Advance(DeltaTime);
	for (auto It = EffectInstigators.CreateIterator(); It; ++It)
	{
		if (!Runtime.IsActive(It.Key()))
		{
			It.RemoveCurrent();
		}
	}

	return false;
}
