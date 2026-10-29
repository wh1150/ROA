#include "Camera/Modifier/TerCameraModifier_Effects.h"

#include "Camera/TerCameraCollision.h"
#include "Camera/TerCameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Player/Component/TerLockOnComponent.h"
#include "GameFramework/Character.h"
#include "Camera/TerCameraTags.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "HAL/PlatformTime.h"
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

	if (const FTerCameraOffsetEffect* OffsetEffect = EffectSet->FindOffsetEffect(EffectTag))
	{
		return PlayOffset(EffectTag, *OffsetEffect);
	}
	if (const FTerCameraAlignEffect* AlignEffect = EffectSet->FindAlignEffect(EffectTag))
	{
		return PlayAlign(EffectTag, *AlignEffect);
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

void UTerCameraModifier_Effects::StopEffect(const FGameplayTag EffectTag)
{
	if (!EffectTag.IsValid())
	{
		return;
	}
	if (EffectTag == OffsetTag)
	{
		BeginOffsetStop();
		return;
	}
	if (EffectTag == AlignTag)
	{
		ResetAlign();
		return;
	}
	if (EffectTag == TerCameraTags::Effect_FOV_Player_Slow)
	{
		StopJustDodgeEffect();
		return;
	}
	Runtime.Stop(EffectTag);
	EffectInstigators.Remove(EffectTag);
}

bool UTerCameraModifier_Effects::PlayOffset(const FGameplayTag EffectTag, const FTerCameraOffsetEffect& Effect)
{
	const float Duration = EffectSet ? EffectSet->ResolveDuration(Effect) : 0.0f;
	if (Runtime.IsBlocked() || Duration <= 0.0f)
	{
		return false;
	}
	if (OffsetTag.IsValid() && !bOffsetStopping)
	{
		const FTerCameraOffsetEffect* Playing = EffectSet->FindOffsetEffect(OffsetTag);
		if (Playing && Effect.Priority < Playing->Priority)
		{
			// Lower than the playing offset: ignored on purpose, not a failure.
			return true;
		}
	}

	// Start from whatever is applied now (playing, blending or fading) so the camera never jumps.
	OffsetFromLocalDelta = OffsetLastLocalDelta;
	OffsetTag = EffectTag;
	OffsetElapsed = 0.0f;
	OffsetDuration = Duration;
	bOffsetStopping = false;
	OffsetStopElapsed = 0.0f;
	OffsetSuppressionWeight = 1.0f;
	return true;
}

void UTerCameraModifier_Effects::BeginOffsetStop()
{
	if (!OffsetTag.IsValid() || bOffsetStopping)
	{
		return;
	}
	bOffsetStopping = true;
	OffsetStopElapsed = 0.0f;
	OffsetStopLocalDelta = OffsetLastLocalDelta;
}

void UTerCameraModifier_Effects::ResetOffset()
{
	OffsetTag = FGameplayTag();
	OffsetElapsed = 0.0f;
	OffsetDuration = 0.0f;
	OffsetFromLocalDelta = FVector::ZeroVector;
	OffsetLastLocalDelta = FVector::ZeroVector;
	bOffsetStopping = false;
	OffsetStopElapsed = 0.0f;
	OffsetStopLocalDelta = FVector::ZeroVector;
	OffsetSuppressionWeight = 1.0f;
}

FVector UTerCameraModifier_Effects::ComputeOffsetTarget(const FTerCameraOffsetEffect& Effect, const FMinimalViewInfo& POV) const
{
	if (Effect.Mode == ETerCameraOffsetMode::Additive)
	{
		return POV.Location + POV.Rotation.RotateVector(Effect.Offset);
	}

	const AActor* Target = CameraOwner ? CameraOwner->GetViewTarget() : nullptr;
	if (!Target)
	{
		return POV.Location;
	}
	// Same pivot as UTerCameraMode::GetPivotLocation, without the mode's location lag.
	FVector Pivot = Target->GetActorLocation();
	if (const ACharacter* Character = Cast<ACharacter>(Target))
	{
		const ACharacter* CharacterCDO = Character->GetClass()->GetDefaultObject<ACharacter>();
		Pivot += FVector::UpVector * ((CharacterCDO->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()
			- Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()) + CharacterCDO->BaseEyeHeight);
	}
	else if (const APawn* Pawn = Cast<APawn>(Target))
	{
		Pivot = Pawn->GetPawnViewLocation();
	}
	Pivot += FVector::UpVector * Effect.PivotHeightOffset;

	const UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(Target);
	const float ArmLength = Effect.ArmLength * (Effect.bApplyUserZoom && Camera ? Camera->GetZoomArmLengthMultiplier() : 1.0f);
	return Pivot - POV.Rotation.Vector() * ArmLength
		+ POV.Rotation.RotateVector(FVector(0.0f, Effect.CameraRightOffset, Effect.CameraUpOffset));
}

void UTerCameraModifier_Effects::ApplyOffset(const float DeltaTime, FMinimalViewInfo& InOutPOV,
	const TConstArrayView<const AActor*> IgnoredActors)
{
	const FTerCameraOffsetEffect* Effect = OffsetTag.IsValid() && EffectSet ? EffectSet->FindOffsetEffect(OffsetTag) : nullptr;
	if (!Effect)
	{
		ResetOffset();
		return;
	}

	const FVector BaseLocation = InOutPOV.Location;
	const FRotator BaseRotation = InOutPOV.Rotation;
	FVector Delta = FVector::ZeroVector;
	if (bOffsetStopping)
	{
		const float StopAlpha = Effect->StopBlendTime > 0.0f ? FMath::Clamp(OffsetStopElapsed / Effect->StopBlendTime, 0.0f, 1.0f) : 1.0f;
		Delta = BaseRotation.RotateVector(OffsetStopLocalDelta) * (1.0f - FMath::SmoothStep(0.0f, 1.0f, StopAlpha));
	}
	else
	{
		const float Weight = Effect->Curve
			? FMath::Clamp(UTerCameraEffectSet::EvaluateCurve(Effect->Curve, OffsetElapsed, OffsetDuration), 0.0f, 1.0f)
			: 1.0f;
		const AActor* Target = CameraOwner ? CameraOwner->GetViewTarget() : nullptr;
		const UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(Target);
		const bool bSuppressed = Camera && Camera->GetTopRequestPriority() > static_cast<int32>(Effect->Priority);
		OffsetSuppressionWeight = Effect->BlendTime > 0.0f
			? FMath::FInterpConstantTo(OffsetSuppressionWeight, bSuppressed ? 0.0f : 1.0f, DeltaTime, 1.0f / Effect->BlendTime)
			: (bSuppressed ? 0.0f : 1.0f);
		const FVector EffectDelta = (ComputeOffsetTarget(*Effect, InOutPOV) - BaseLocation) * (Weight * OffsetSuppressionWeight);
		const float BlendAlpha = Effect->BlendTime > 0.0f ? FMath::Clamp(OffsetElapsed / Effect->BlendTime, 0.0f, 1.0f) : 1.0f;
		Delta = FMath::Lerp(BaseRotation.RotateVector(OffsetFromLocalDelta), EffectDelta, FMath::SmoothStep(0.0f, 1.0f, BlendAlpha));
	}

	if (!Delta.IsNearlyZero())
	{
		const FVector DesiredLocation = BaseLocation + Delta;
		const float SweepFraction = TerCameraCollision::SweepSegment(
			GetWorld(), BaseLocation, DesiredLocation, Effect->CollisionSweepRadius, IgnoredActors);
		InOutPOV.Location = FMath::Lerp(BaseLocation, DesiredLocation, SweepFraction);
	}
	OffsetLastLocalDelta = BaseRotation.UnrotateVector(InOutPOV.Location - BaseLocation);

	if (bOffsetStopping)
	{
		OffsetStopElapsed += DeltaTime;
		if (OffsetStopElapsed >= Effect->StopBlendTime)
		{
			ResetOffset();
		}
	}
	else
	{
		OffsetElapsed += DeltaTime;
		if (OffsetElapsed >= OffsetDuration)
		{
			// A curve that does not end at zero still returns smoothly.
			BeginOffsetStop();
		}
	}
}

bool UTerCameraModifier_Effects::PlayAlign(const FGameplayTag EffectTag, const FTerCameraAlignEffect& Effect)
{
	const float Duration = EffectSet ? EffectSet->ResolveDuration(Effect) : 0.0f;
	if (Runtime.IsBlocked() || Duration <= 0.0f)
	{
		return false;
	}
	if (AlignTag.IsValid())
	{
		const FTerCameraAlignEffect* Playing = EffectSet->FindAlignEffect(AlignTag);
		if (Playing && Effect.Priority < Playing->Priority)
		{
			// Lower than the playing align: ignored on purpose, not a failure.
			return true;
		}
	}

	AlignTag = EffectTag;
	AlignElapsed = 0.0f;
	AlignDuration = Duration;
	AlignProgress = 0.0f;
	SetLookInputBlocked(Effect.bBlockLookInput);
	return true;
}

void UTerCameraModifier_Effects::ResetAlign()
{
	SetLookInputBlocked(false);
	AlignTag = FGameplayTag();
	AlignElapsed = 0.0f;
	AlignDuration = 0.0f;
	AlignProgress = 0.0f;
}

void UTerCameraModifier_Effects::SetLookInputBlocked(const bool bBlocked)
{
	if (bLookInputBlocked == bBlocked)
	{
		return;
	}
	// SetIgnoreLookInput is a counter shared with other systems, so only undo our own increment.
	if (APlayerController* PlayerController = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr)
	{
		PlayerController->SetIgnoreLookInput(bBlocked);
	}
	bLookInputBlocked = bBlocked;
}

void UTerCameraModifier_Effects::ApplyAlign(const float DeltaTime)
{
	const FTerCameraAlignEffect* Effect = AlignTag.IsValid() && EffectSet ? EffectSet->FindAlignEffect(AlignTag) : nullptr;
	APlayerController* PlayerController = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr;
	const APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
	if (!Effect || !Pawn)
	{
		ResetAlign();
		return;
	}

	AlignElapsed += DeltaTime;
	const float Progress = Effect->Curve
		? FMath::Clamp(UTerCameraEffectSet::EvaluateCurve(Effect->Curve, AlignElapsed, AlignDuration), 0.0f, 1.0f)
		: FMath::Clamp(AlignElapsed / AlignDuration, 0.0f, 1.0f);
	const UTerLockOnComponent* LockOn = Pawn->FindComponentByClass<UTerLockOnComponent>();
	const UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(Pawn);
	const bool bSkip = (LockOn && LockOn->IsLockedOn())
		|| (Camera && Camera->GetTopRequestPriority() > static_cast<int32>(Effect->Priority));
	if (!bSkip && Progress > AlignProgress)
	{
		// Move the share of the remaining turn that this frame's progress covers. Look input (when not
		// blocked) is kept, and progress 1 lands exactly on the target.
		const float Step = AlignProgress < 1.0f ? (Progress - AlignProgress) / (1.0f - AlignProgress) : 1.0f;
		const FRotator Current = PlayerController->GetControlRotation();
		FRotator Target = Current;
		if (Effect->YawSource == ETerCameraAlignYaw::OwnerForward)
		{
			Target.Yaw = Pawn->GetActorRotation().Yaw + Effect->YawOffset;
		}
		if (Effect->bAlignPitch)
		{
			Target.Pitch = Effect->Pitch;
		}
		const FRotator Delta = (Target - Current).GetNormalized();
		PlayerController->SetControlRotation((Current + Delta * Step).GetNormalized());
	}
	AlignProgress = FMath::Max(AlignProgress, Progress);

	if (AlignElapsed >= AlignDuration)
	{
		ResetAlign();
	}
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
	StopScreenNoise();
	Runtime.Clear();
	ResetOffset();
	ResetAlign();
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
		ResetOffset();
		ResetAlign();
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
	// Death Screen은 시네마 억제 중에도 표시되므로 게임플레이 연출 차단과 별도로 처리한다.
	UpdateScreenNoise();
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
	if (AlignTag.IsValid())
	{
		ApplyAlign(DeltaTime);
	}
	if (ActiveTags.IsEmpty() && !OffsetTag.IsValid())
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

	ApplyOffset(DeltaTime, InOutPOV, IgnoredActors);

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

void UTerCameraModifier_Effects::PlayScreenNoise(UObject* Source, const FTerCameraScreenNoiseSettings& Settings)
{
	if (!Source || !Settings.Material || !Settings.Material->IsPostProcessMaterial()
		|| !FMath::IsFinite(Settings.Duration) || Settings.Duration <= 0.0f) return;
	if (!ScreenNoiseMID || ScreenNoiseSettings.Material != Settings.Material)
	{
		ScreenNoiseMID = UMaterialInstanceDynamic::Create(Settings.Material, this);
	}
	ScreenNoiseSource = Source;
	ScreenNoiseSettings = Settings;
	ScreenNoiseStartedAt = FPlatformTime::Seconds();
	ScreenNoiseMID->SetScalarParameterValue(TEXT("NoiseAge"), 0.0f);
	ScreenNoiseMID->SetScalarParameterValue(TEXT("NoiseStrength"), Settings.EvaluateStrength(0.0f));
}

void UTerCameraModifier_Effects::StopScreenNoise(UObject* Source)
{
	if (Source && ScreenNoiseSource.Get() != Source) return;
	ScreenNoiseMID = nullptr;
	ScreenNoiseSettings = FTerCameraScreenNoiseSettings();
	ScreenNoiseSource.Reset();
}

void UTerCameraModifier_Effects::UpdateScreenNoise()
{
	if (!ScreenNoiseMID) return;
	const float Age = static_cast<float>(FPlatformTime::Seconds() - ScreenNoiseStartedAt);
	if (!ScreenNoiseSource.IsValid() || Age >= ScreenNoiseSettings.Duration || !CameraOwner)
	{
		StopScreenNoise();
		return;
	}
	ScreenNoiseMID->SetScalarParameterValue(TEXT("NoiseAge"), Age);
	ScreenNoiseMID->SetScalarParameterValue(TEXT("NoiseStrength"), ScreenNoiseSettings.EvaluateStrength(Age));
	FPostProcessSettings Settings;
	Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, ScreenNoiseMID));
	CameraOwner->AddCachedPPBlend(Settings, 1.0f);
}
