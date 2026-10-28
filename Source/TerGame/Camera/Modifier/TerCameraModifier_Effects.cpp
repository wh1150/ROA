#include "Camera/Modifier/TerCameraModifier_Effects.h"

#include "Camera/TerCameraCollision.h"
#include "Camera/TerCameraTags.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Data/TerCharacterMovementProfile.h"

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

bool UTerCameraModifier_Effects::PlayEffect(const FGameplayTag EffectTag, AActor* Instigator,
	const float PostProcessDuration)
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
	if (EffectTag == TerCameraTags::Effect_FOV_Player_Slow && GetWorld())
	{
		JustDodgeInstance = nullptr;
		const APawn* Pawn = Cast<APawn>(Instigator);
		const UTerCharacterMovementComponent* Movement = Pawn
			? Cast<UTerCharacterMovementComponent>(Pawn->GetMovementComponent()) : nullptr;
		const UTerCharacterMovementProfile* Profile = Movement ? Movement->GetLocomotionData() : nullptr;
		JustDodgeMaterial = Profile ? Profile->JustDodgeMaterial.Get() : nullptr;
		JustDodgeStrengthCurve = Profile ? Profile->JustDodgeStrengthCurve.Get() : nullptr;
		JustDodgeDuration = PostProcessDuration;
		if (JustDodgeMaterial && JustDodgeMaterial->IsPostProcessMaterial() && JustDodgeStrengthCurve &&
			FMath::IsFinite(JustDodgeDuration) && JustDodgeDuration > 0.0f)
		{
			JustDodgeInstance = UMaterialInstanceDynamic::Create(JustDodgeMaterial, this);
			JustDodgeStartTime = GetWorld()->GetRealTimeSeconds();
		}
	}
	return true;
}

void UTerCameraModifier_Effects::StopJustDodgeEffect()
{
	Runtime.Stop(TerCameraTags::Effect_FOV_Player_Slow);
	EffectInstigators.Remove(TerCameraTags::Effect_FOV_Player_Slow);
	JustDodgeInstance = nullptr;
	JustDodgeMaterial = nullptr;
	JustDodgeStrengthCurve = nullptr;
	JustDodgeDuration = 0.0f;
}

void UTerCameraModifier_Effects::ClearEffects()
{
	Runtime.Clear();
	EffectInstigators.Reset();
	JustDodgeInstance = nullptr;
	ChromaticAberrationDuration = 0.0f;
	ChromaticAberrationCurve = nullptr;
	DistortionMaterial = nullptr;
	DistortionStrengthCurve = nullptr;
}

void UTerCameraModifier_Effects::SetCinematicBlocked(const bool bBlocked)
{
	Runtime.SetBlocked(bBlocked);
	if (bBlocked)
	{
		EffectInstigators.Reset();
		JustDodgeInstance = nullptr;
		ChromaticAberrationDuration = 0.0f;
		ChromaticAberrationCurve = nullptr;
		DistortionMaterial = nullptr;
		DistortionStrengthCurve = nullptr;
	}
}

void UTerCameraModifier_Effects::UpdateJustDodge()
{
	if (!JustDodgeInstance || !CameraOwner || !GetWorld())
	{
		return;
	}
	const float Progress = static_cast<float>((GetWorld()->GetRealTimeSeconds() - JustDodgeStartTime) / JustDodgeDuration);
	if (Progress >= 1.0f)
	{
		JustDodgeInstance = nullptr;
		return;
	}
	const float CurveValue = JustDodgeStrengthCurve->GetFloatValue(FMath::Clamp(Progress, 0.0f, 1.0f));
	JustDodgeInstance->SetScalarParameterValue(TEXT("EffectStrength"),
		FMath::IsFinite(CurveValue) ? FMath::Clamp(CurveValue, 0.0f, 1.0f) : 0.0f);
	FPostProcessSettings Settings;
	Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, JustDodgeInstance));
	CameraOwner->AddCachedPPBlend(Settings, 1.0f);
}

void UTerCameraModifier_Effects::PlayDistortion(UMaterialInterface* Material, const float Duration,
	const float Strength, UCurveFloat* StrengthCurve, const FName StrengthParameterName)
{
	if (Runtime.IsBlocked() || !GetWorld() || !Material || !Material->IsPostProcessMaterial() ||
		!FMath::IsFinite(Duration) || Duration <= 0.0f || !FMath::IsFinite(Strength) || Strength < 0.0f ||
		StrengthParameterName.IsNone())
	{
		return;
	}
	// A new notify replaces the previous distortion on this camera.
	DistortionMaterial = UMaterialInstanceDynamic::Create(Material, this);
	DistortionStrengthCurve = StrengthCurve;
	DistortionStartTime = GetWorld()->GetRealTimeSeconds();
	DistortionDuration = Duration;
	DistortionStrength = Strength;
	DistortionStrengthParameterName = StrengthParameterName;
}

void UTerCameraModifier_Effects::UpdateDistortion()
{
	if (!DistortionMaterial || !CameraOwner || !GetWorld())
	{
		return;
	}
	const float Progress = static_cast<float>((GetWorld()->GetRealTimeSeconds() - DistortionStartTime) / DistortionDuration);
	if (Progress >= 1.0f)
	{
		DistortionMaterial = nullptr;
		DistortionStrengthCurve = nullptr;
		return;
	}
	const float NormalizedTime = FMath::Clamp(Progress, 0.0f, 1.0f);
	const float CurveValue = DistortionStrengthCurve ? DistortionStrengthCurve->GetFloatValue(NormalizedTime) : 1.0f;
	const float Strength = FMath::IsFinite(CurveValue) ? FMath::Max(0.0f, CurveValue) * DistortionStrength : 0.0f;
	DistortionMaterial->SetScalarParameterValue(DistortionStrengthParameterName, Strength);
	DistortionMaterial->SetScalarParameterValue(TEXT("DistortionProgress"), NormalizedTime);
	FPostProcessSettings Settings;
	Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, DistortionMaterial));
	CameraOwner->AddCachedPPBlend(Settings, 1.0f);
}

void UTerCameraModifier_Effects::PlayChromaticAberration(const float Duration, const float Intensity,
	UCurveFloat* IntensityCurve)
{
	if (Runtime.IsBlocked() || !GetWorld() || !FMath::IsFinite(Duration) || Duration <= 0.0f ||
		!FMath::IsFinite(Intensity) || Intensity < 0.0f)
	{
		return;
	}
	ChromaticAberrationStartTime = GetWorld()->GetRealTimeSeconds();
	ChromaticAberrationDuration = Duration;
	ChromaticAberrationIntensity = FMath::Clamp(Intensity, 0.0f, 5.0f);
	ChromaticAberrationCurve = IntensityCurve;
}

void UTerCameraModifier_Effects::UpdateChromaticAberration()
{
	if (ChromaticAberrationDuration <= 0.0f || !CameraOwner || !GetWorld())
	{
		return;
	}
	const float Progress = static_cast<float>(
		(GetWorld()->GetRealTimeSeconds() - ChromaticAberrationStartTime) / ChromaticAberrationDuration);
	if (Progress >= 1.0f)
	{
		ChromaticAberrationDuration = 0.0f;
		ChromaticAberrationCurve = nullptr;
		return;
	}
	const float CurveValue = ChromaticAberrationCurve
		? ChromaticAberrationCurve->GetFloatValue(FMath::Clamp(Progress, 0.0f, 1.0f)) : 1.0f;
	FPostProcessSettings Settings;
	Settings.bOverride_SceneFringeIntensity = true;
	Settings.SceneFringeIntensity = FMath::IsFinite(CurveValue)
		? FMath::Clamp(ChromaticAberrationIntensity * CurveValue, 0.0f, 5.0f) : 0.0f;
	CameraOwner->AddCachedPPBlend(Settings, 1.0f);
}

bool UTerCameraModifier_Effects::ModifyCamera(const float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	if (!Runtime.IsBlocked())
	{
		UpdateDistortion();
		UpdateChromaticAberration();
		UpdateJustDodge();
	}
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
