#include "Camera/Mode/TerCameraMode.h"

#include "Camera/TerCameraCollision.h"
#include "Camera/TerCameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

FTerCameraModeView::FTerCameraModeView()
	: Location(ForceInit)
	, Rotation(ForceInit)
	, ControlRotation(ForceInit)
	, FieldOfView(TER_CAMERA_DEFAULT_FOV)
	, bPreserveMovementReferenceYaw(false)
{
}

void FTerCameraModeView::Blend(const FTerCameraModeView& Other, float OtherWeight)
{
	// Input policy follows the incoming mode from the start of the transition.
	bUseViewYawForMovement = Other.bUseViewYawForMovement;
	bPreserveMovementReferenceYaw = Other.bPreserveMovementReferenceYaw;
	if (OtherWeight <= 0.0f)
	{
		return;
	}

	if (OtherWeight >= 1.0f)
	{
		*this = Other;
		return;
	}

	Location = FMath::Lerp(Location, Other.Location, OtherWeight);

	const FRotator DeltaRotation = (Other.Rotation - Rotation).GetNormalized();
	Rotation = Rotation + (OtherWeight * DeltaRotation);

	const FRotator DeltaControlRotation = (Other.ControlRotation - ControlRotation).GetNormalized();
	ControlRotation = ControlRotation + (OtherWeight * DeltaControlRotation);

	FieldOfView = FMath::Lerp(FieldOfView, Other.FieldOfView, OtherWeight);
}

bool UTerCameraMode::IsProfilePresentationComplete(FGameplayTag) const
{
	return false;
}

bool UTerCameraMode::HasProfile(FGameplayTag ProfileTag) const
{
	return false;
}

bool UTerCameraMode::AcceptsEffectType(FGameplayTag EffectType) const
{
	return AcceptedEffectTypes.HasTagExact(EffectType);
}

UTerCameraMode::UTerCameraMode()
{
	FieldOfView = TER_CAMERA_DEFAULT_FOV;
	ViewPitchMin = TER_CAMERA_DEFAULT_PITCH_MIN;
	ViewPitchMax = TER_CAMERA_DEFAULT_PITCH_MAX;

	BlendTime = 0.5f;
	BlendFunction = ETerCameraModeBlendFunction::EaseOut;
	BlendExponent = 4.0f;
	BlendAlpha = 1.0f;
	BlendWeight = 1.0f;
	bResetInterpolation = false;
}

UTerCameraComponent* UTerCameraMode::GetTerCameraComponent() const
{
	return CastChecked<UTerCameraComponent>(GetOuter());
}

UWorld* UTerCameraMode::GetWorld() const
{
	return HasAnyFlags(RF_ClassDefaultObject) ? nullptr : GetOuter()->GetWorld();
}

AActor* UTerCameraMode::GetTargetActor() const
{
	return GetTerCameraComponent()->GetTargetActor();
}

void UTerCameraMode::OnActivation()
{
	bResetInterpolation = true;
}

void UTerCameraMode::ResetAfterTeleport()
{
	bResetInterpolation = true;
	CollisionState = FTerCameraCollisionState();
}

FVector UTerCameraMode::GetPivotLocation() const
{
	const AActor* TargetActor = GetTargetActor();
	check(TargetActor);

	if (const ACharacter* TargetCharacter = Cast<ACharacter>(TargetActor))
	{
		// Keep the pivot at standing eye height while the capsule shrinks.
		const ACharacter* TargetCharacterCDO = TargetCharacter->GetClass()->GetDefaultObject<ACharacter>();
		const float DefaultHalfHeight = TargetCharacterCDO->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
		const float ActualHalfHeight = TargetCharacter->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
		const float HeightAdjustment = (DefaultHalfHeight - ActualHalfHeight) + TargetCharacterCDO->BaseEyeHeight;

		return TargetCharacter->GetActorLocation() + (FVector::UpVector * HeightAdjustment);
	}

	if (const APawn* TargetPawn = Cast<APawn>(TargetActor))
	{
		return TargetPawn->GetPawnViewLocation();
	}

	return TargetActor->GetActorLocation();
}

FRotator UTerCameraMode::GetPivotRotation() const
{
	const AActor* TargetActor = GetTargetActor();
	check(TargetActor);

	if (const APawn* TargetPawn = Cast<APawn>(TargetActor))
	{
		return TargetPawn->GetViewRotation();
	}

	return TargetActor->GetActorRotation();
}

FVector UTerCameraMode::ResolveCameraCollision(
	const FVector& SweepStart,
	const FVector& DesiredLocation,
	float DeltaTime,
	bool bCollisionEnabled,
	float SweepRadius,
	float RecoveryInterpSpeed,
	const AActor* AdditionalIgnoredActor)
{
	const FVector Segment = DesiredLocation - SweepStart;
	const float DesiredDistance = static_cast<float>(Segment.Size());
	const UWorld* World = GetWorld();
	if (!bCollisionEnabled || !World || SweepRadius <= 0.0f || DesiredDistance <= UE_KINDA_SMALL_NUMBER)
	{
		CollisionState.Distance = DesiredDistance;
		CollisionState.PullDistance = 0.0f;
		return DesiredLocation;
	}

	TArray<const AActor*, TInlineAllocator<2>> IgnoredActors;
	IgnoredActors.Add(GetTerCameraComponent()->GetOwner());
	if (AdditionalIgnoredActor)
	{
		IgnoredActors.Add(AdditionalIgnoredActor);
	}

	const float UnobstructedFraction = TerCameraCollision::SweepSegment(
		World,
		SweepStart,
		DesiredLocation,
		SweepRadius,
		IgnoredActors);
	const float Distance = TerCameraCollision::ResolveDistance(
		CollisionState,
		DesiredDistance,
		DesiredDistance * UnobstructedFraction,
		DeltaTime,
		RecoveryInterpSpeed,
		bResetInterpolation);

	return SweepStart + Segment * (Distance / DesiredDistance);
}

void UTerCameraMode::UpdateCameraMode(float DeltaTime)
{
	UpdateView(DeltaTime);
	UpdateBlending(DeltaTime);

	bResetInterpolation = false;
}

void UTerCameraMode::UpdateView(float DeltaTime)
{
	const FVector PivotLocation = GetPivotLocation();
	FRotator PivotRotation = GetPivotRotation();
	PivotRotation.Pitch = FMath::ClampAngle(PivotRotation.Pitch, ViewPitchMin, ViewPitchMax);

	View.Location = PivotLocation;
	View.Rotation = PivotRotation;
	View.ControlRotation = View.Rotation;
	View.FieldOfView = FieldOfView;
}

void UTerCameraMode::SetBlendWeight(float Weight)
{
	BlendWeight = FMath::Clamp(Weight, 0.0f, 1.0f);

	// Recover the linear alpha that produces this weight under the blend function.
	const float Exponent = GetEffectiveBlendExponent();
	const float InvExponent = (Exponent > 0.0f) ? (1.0f / Exponent) : 1.0f;

	switch (GetEffectiveBlendFunction())
	{
	case ETerCameraModeBlendFunction::Linear:
		BlendAlpha = BlendWeight;
		break;
	case ETerCameraModeBlendFunction::EaseIn:
		BlendAlpha = FMath::InterpEaseIn(0.0f, 1.0f, BlendWeight, InvExponent);
		break;
	case ETerCameraModeBlendFunction::EaseOut:
		BlendAlpha = FMath::InterpEaseOut(0.0f, 1.0f, BlendWeight, InvExponent);
		break;
	case ETerCameraModeBlendFunction::EaseInOut:
		BlendAlpha = FMath::InterpEaseInOut(0.0f, 1.0f, BlendWeight, InvExponent);
		break;
	default:
		checkf(false, TEXT("SetBlendWeight: Invalid BlendFunction [%d]"), static_cast<uint8>(BlendFunction));
		break;
	}
}

void UTerCameraMode::UpdateBlending(float DeltaTime)
{
	const float Duration = TransitionBlendTimeOverride >= 0.0f ? TransitionBlendTimeOverride : BlendTime;
	if (Duration > 0.0f)
	{
		BlendAlpha = FMath::Min(BlendAlpha + (DeltaTime / Duration), 1.0f);
	}
	else
	{
		BlendAlpha = 1.0f;
	}

	const float Exponent = (GetEffectiveBlendExponent() > 0.0f) ? GetEffectiveBlendExponent() : 1.0f;

	switch (GetEffectiveBlendFunction())
	{
	case ETerCameraModeBlendFunction::Linear:
		BlendWeight = BlendAlpha;
		break;
	case ETerCameraModeBlendFunction::EaseIn:
		BlendWeight = FMath::InterpEaseIn(0.0f, 1.0f, BlendAlpha, Exponent);
		break;
	case ETerCameraModeBlendFunction::EaseOut:
		BlendWeight = FMath::InterpEaseOut(0.0f, 1.0f, BlendAlpha, Exponent);
		break;
	case ETerCameraModeBlendFunction::EaseInOut:
		BlendWeight = FMath::InterpEaseInOut(0.0f, 1.0f, BlendAlpha, Exponent);
		break;
	default:
		checkf(false, TEXT("UpdateBlending: Invalid BlendFunction [%d]"), static_cast<uint8>(BlendFunction));
		break;
	}
}

void UTerCameraMode::DrawDebug(UCanvas* Canvas) const
{
	check(Canvas);

	FDisplayDebugManager& DisplayDebugManager = Canvas->DisplayDebugManager;
	DisplayDebugManager.SetDrawColor(FColor::White);
	DisplayDebugManager.DrawString(FString::Printf(TEXT("      TerCameraMode: %s (%f)"), *GetName(), BlendWeight));
}

void UTerCameraModeStack::PushCameraMode(TSubclassOf<UTerCameraMode> CameraModeClass)
{
	if (!CameraModeClass)
	{
		return;
	}

	UTerCameraMode* CameraMode = GetCameraModeInstance(CameraModeClass);
	check(CameraMode);

	int32 StackSize = CameraModeStack.Num();
	if ((StackSize > 0) && (CameraModeStack[0] == CameraMode))
	{
		return;
	}
	CameraMode->TransitionBlendTimeOverride = StackSize > 0 ? CameraModeStack[0]->GetBlendOutTimeOverride() : -1.0f;
	CameraMode->bTransitionCurveOverride = StackSize > 0
		&& CameraModeStack[0]->GetBlendOutCurveOverride(CameraMode->TransitionBlendFunction, CameraMode->TransitionBlendExponent);

	// If the mode is already in the stack, keep its current contribution as the starting weight.
	int32 ExistingStackIndex = INDEX_NONE;
	float ExistingStackContribution = 1.0f;

	for (int32 StackIndex = 0; StackIndex < StackSize; ++StackIndex)
	{
		if (CameraModeStack[StackIndex] == CameraMode)
		{
			ExistingStackIndex = StackIndex;
			ExistingStackContribution *= CameraMode->GetBlendWeight();
			break;
		}

		ExistingStackContribution *= (1.0f - CameraModeStack[StackIndex]->GetBlendWeight());
	}

	if (ExistingStackIndex != INDEX_NONE)
	{
		CameraModeStack.RemoveAt(ExistingStackIndex);
		StackSize--;
	}
	else
	{
		ExistingStackContribution = 0.0f;
	}

	const float Duration = CameraMode->TransitionBlendTimeOverride >= 0.0f ?
		CameraMode->TransitionBlendTimeOverride : CameraMode->GetBlendTime();
	const bool bShouldBlend = (Duration > 0.0f) && (StackSize > 0);
	CameraMode->SetBlendWeight(bShouldBlend ? ExistingStackContribution : 1.0f);

	CameraModeStack.Insert(CameraMode, 0);

	// The bottom of the stack is always fully weighted.
	CameraModeStack.Last()->SetBlendWeight(1.0f);

	if (ExistingStackIndex == INDEX_NONE)
	{
		CameraMode->OnActivation();
	}
}

bool UTerCameraModeStack::EvaluateStack(float DeltaTime, FTerCameraModeView& OutCameraModeView)
{
	if (CameraModeStack.IsEmpty())
	{
		return false;
	}

	UpdateStack(DeltaTime);
	BlendStack(OutCameraModeView);
	return true;
}

void UTerCameraModeStack::ResetAfterTeleport()
{
	for (UTerCameraMode* Mode : CameraModeInstances)
	{
		Mode->ResetAfterTeleport();
	}
	if (!CameraModeStack.IsEmpty())
	{
		CameraModeStack[0]->SetBlendWeight(1.0f);
	}
}

void UTerCameraModeStack::DeactivateAll()
{
	for (UTerCameraMode* CameraMode : CameraModeStack)
	{
		if (CameraMode)
		{
			CameraMode->OnDeactivation();
		}
	}

	CameraModeStack.Reset();
}

UTerCameraMode* UTerCameraModeStack::FindCameraModeInstance(TSubclassOf<UTerCameraMode> CameraModeClass) const
{
	for (UTerCameraMode* CameraMode : CameraModeInstances)
	{
		if (CameraMode && CameraMode->GetClass() == CameraModeClass)
		{
			return CameraMode;
		}
	}

	return nullptr;
}

UTerCameraMode* UTerCameraModeStack::GetCameraModeInstance(TSubclassOf<UTerCameraMode> CameraModeClass)
{
	check(CameraModeClass);

	if (UTerCameraMode* ExistingCameraMode = FindCameraModeInstance(CameraModeClass))
	{
		return ExistingCameraMode;
	}

	UTerCameraMode* NewCameraMode = NewObject<UTerCameraMode>(GetOuter(), CameraModeClass, NAME_None, RF_NoFlags);
	check(NewCameraMode);

	CameraModeInstances.Add(NewCameraMode);
	return NewCameraMode;
}

void UTerCameraModeStack::UpdateStack(float DeltaTime)
{
	const int32 StackSize = CameraModeStack.Num();

	int32 RemoveCount = 0;
	int32 RemoveIndex = INDEX_NONE;

	for (int32 StackIndex = 0; StackIndex < StackSize; ++StackIndex)
	{
		UTerCameraMode* CameraMode = CameraModeStack[StackIndex];
		check(CameraMode);

		CameraMode->UpdateCameraMode(DeltaTime);

		if (CameraMode->GetBlendWeight() >= 1.0f)
		{
			// Everything below a fully blended mode no longer contributes.
			RemoveIndex = StackIndex + 1;
			RemoveCount = StackSize - RemoveIndex;
			break;
		}
	}

	if (RemoveCount > 0)
	{
		for (int32 StackIndex = RemoveIndex; StackIndex < StackSize; ++StackIndex)
		{
			CameraModeStack[StackIndex]->OnDeactivation();
		}

		CameraModeStack.RemoveAt(RemoveIndex, RemoveCount);
	}
}

void UTerCameraModeStack::BlendStack(FTerCameraModeView& OutCameraModeView) const
{
	const int32 StackSize = CameraModeStack.Num();

	// Start at the bottom and blend up the stack.
	OutCameraModeView = CameraModeStack[StackSize - 1]->GetCameraModeView();

	for (int32 StackIndex = StackSize - 2; StackIndex >= 0; --StackIndex)
	{
		const UTerCameraMode* CameraMode = CameraModeStack[StackIndex];
		OutCameraModeView.Blend(CameraMode->GetCameraModeView(), CameraMode->GetBlendWeight());
	}
}

void UTerCameraModeStack::DrawDebug(UCanvas* Canvas) const
{
	check(Canvas);

	FDisplayDebugManager& DisplayDebugManager = Canvas->DisplayDebugManager;
	DisplayDebugManager.SetDrawColor(FColor::Green);
	DisplayDebugManager.DrawString(TEXT("   --- Camera Modes (Begin) ---"));

	for (const UTerCameraMode* CameraMode : CameraModeStack)
	{
		CameraMode->DrawDebug(Canvas);
	}

	DisplayDebugManager.SetDrawColor(FColor::Green);
	DisplayDebugManager.DrawString(TEXT("   --- Camera Modes (End) ---"));
}

void FTerCameraModeView::ApplySpatialTransition(const FTransform& Transform)
{
	Location = Transform.TransformPosition(Location);
	Rotation = (Transform.GetRotation() * Rotation.Quaternion()).Rotator();
	ControlRotation.Yaw = FRotator::NormalizeAxis(ControlRotation.Yaw + Transform.Rotator().Yaw);
}

void UTerCameraMode::ApplySpatialTransition(const FTransform& Transform)
{
	View.ApplySpatialTransition(Transform);
}

void UTerCameraModeStack::ApplySpatialTransition(const FTransform& Transform)
{
	for (UTerCameraMode* Mode : CameraModeInstances)
	{
		Mode->ApplySpatialTransition(Transform);
	}
}
