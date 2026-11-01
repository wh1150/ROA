#include "Camera/ScreenEffect/TerScreenEffect.h"

#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/TerCameraComponent.h"
#include "Camera/TerCameraCollision.h"
#include "Camera/TerCameraTags.h"
#include "Camera/TerPlayerCameraManager.h"
#include "Camera/CameraShakeBase.h"
#include "Components/CapsuleComponent.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

namespace TerScreenEffectPrivate
{
	float Sample(const UCurveFloat* Curve, float Progress)
	{
		return UTerCameraEffectSet::EvaluateCurve(Curve, Progress, 1.0f);
	}

	void MoveWithCollision(FTerScreenEffectContext& Context, FVector Desired, float Radius)
	{
		const AActor* Ignored[] =
		{
			Context.Playback->Target.Get(),
			Context.Playback->Instigator.Get()
		};
		const float Fraction = TerCameraCollision::SweepSegment(Context.Camera->GetWorld(),
			Context.POV->Location, Desired, Radius, MakeArrayView(Ignored));
		Context.POV->Location = FMath::Lerp(Context.POV->Location, Desired, Fraction);
	}

	bool Accepts(FTerScreenEffectContext& Context, FGameplayTag Type)
	{
		const UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(Context.Camera->GetViewTarget());
		return Camera && Camera->AcceptsCameraEffect(Type);
	}
}

float UTerScreenEffectElement::ResolveDuration(float RequestDuration) const
{
	if (LengthMode == ETerScreenEffectLength::Persistent)
	{
		return 0.0f;
	}
	if (LengthMode == ETerScreenEffectLength::Request && RequestDuration > 0.0f)
	{
		return RequestDuration;
	}
	return FixedDuration;
}

void UTerScreenEffectElement::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
}

void UTerScreenEffectElement::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
}

void UTerScreenEffectFOV::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
	Context.POV->FOV += TerScreenEffectPrivate::Sample(Curve, State.Sample) * Strength * State.Weight;
}

void UTerScreenEffectFOV::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(Curve);
}

void UTerScreenEffectZoom::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
	const FRotator BaseRotation = Context.POV->Rotation;
	const float Dolly = TerScreenEffectPrivate::Sample(DollyCurve, State.Sample) * DollyDistance * State.Weight;
	const FVector Desired = Context.POV->Location + BaseRotation.Vector() * Dolly;
	if (Dolly < 0.0f)
	{
		TerScreenEffectPrivate::MoveWithCollision(Context, Desired, CollisionSweepRadius);
	}
	else
	{
		Context.POV->Location = Desired;
	}
	if (const AActor* Instigator = Context.Playback->Instigator.Get())
	{
		const FVector Direction = Instigator->GetActorLocation() - Context.POV->Location;
		if (!Direction.IsNearlyZero())
		{
			const FQuat Base = BaseRotation.Quaternion();
			const FQuat Target = Direction.Rotation().Quaternion();
			const float Angle = Base.AngularDistance(Target);
			const float CurveWeight = FMath::Clamp(TerScreenEffectPrivate::Sample(RotationWeightCurve, State.Sample), 0.0f, 1.0f);
			const float Alpha = FMath::Min(1.0f, FMath::DegreesToRadians(MaxRotationAngle) / FMath::Max(Angle, UE_SMALL_NUMBER));
			Context.POV->Rotation = FQuat::Slerp(Base, Target, FMath::Clamp(Alpha * CurveWeight * State.Weight, 0.0f, 1.0f)).Rotator();
		}
	}
}

void UTerScreenEffectZoom::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(DollyCurve);
	OutCurves.Add(RotationWeightCurve);
}

void UTerScreenEffectShake::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
	if (LengthMode == ETerScreenEffectLength::Persistent && State.LastLoop != State.ShakeLoop && !State.IsStopping())
	{
		State.ResetShake(false);
	}
	if (!State.bShakeStarted && State.Shake && State.Shake->GetClass() != ShakeClass)
	{
		State.ResetShake();
	}
	if (!State.Shake && ShakeClass)
	{
		State.Shake = NewObject<UCameraShakeBase>(Context.Camera, ShakeClass);
	}
	if (State.Shake && !State.bShakeStarted)
	{
		State.bShakeStarted = true;
		State.Shake->StartShake(Context.Camera, 1.0f, ECameraShakePlaySpace::CameraLocal);
		State.ShakeLoop = State.LastLoop;
	}
	if (State.Shake)
	{
		State.Shake->UpdateAndApplyCameraShake(Context.DeltaTime, Scale * State.Weight, *Context.POV);
	}
}

void UTerScreenEffectOffset::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
	if (!Context.bApplyOffset)
	{
		return;
	}
	const bool bAccepted = TerScreenEffectPrivate::Accepts(Context, TerCameraTags::EffectType_Offset);
	State.Suppression = FMath::FInterpConstantTo(State.Suppression, bAccepted ? 1.0f : 0.0f,
		Context.DeltaTime, 1.0f / FMath::Max(BlendTime, UE_SMALL_NUMBER));
	const float Blend = FMath::Clamp(State.SelectionAge / FMath::Max(BlendTime, UE_SMALL_NUMBER), 0.0f, 1.0f);
	float CurveWeight = 1.0f;
	if (Curve)
	{
		CurveWeight = FMath::Clamp(TerScreenEffectPrivate::Sample(Curve, State.Sample), 0.0f, 1.0f);
	}
	const float Weight = CurveWeight * State.Weight * State.Suppression;
	FVector Desired = Context.POV->Location + Context.POV->Rotation.RotateVector(Offset);
	if (Mode == ETerCameraOffsetMode::Absolute)
	{
		const APawn* Pawn = Context.Playback->Target.Get();
		if (!Pawn)
		{
			return;
		}
		FVector Pivot = Pawn->GetPawnViewLocation();
		if (const ACharacter* Character = Cast<ACharacter>(Pawn))
		{
			const ACharacter* Defaults = Character->GetClass()->GetDefaultObject<ACharacter>();
			Pivot = Character->GetActorLocation() + FVector::UpVector * (Defaults->BaseEyeHeight
				+ Defaults->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()
				- Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight());
		}
		const UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(Context.Camera->GetViewTarget());
		float Arm = ArmLength;
		if (bApplyUserZoom && Camera)
		{
			Arm *= Camera->GetZoomArmLengthMultiplier();
		}
		Desired = Pivot + FVector::UpVector * PivotHeightOffset - Context.POV->Rotation.Vector() * Arm
			+ Context.POV->Rotation.RotateVector(FVector(0.0f, CameraRightOffset, CameraUpOffset));
	}
	FVector Delta = (Desired - Context.POV->Location) * Weight;
	if (State.IsStopping())
	{
		float Fade = 0.0f;
		if (State.StopWeight > UE_SMALL_NUMBER)
		{
			Fade = State.Weight / State.StopWeight;
		}
		float SuppressionRatio = 0.0f;
		if (State.StopSuppression > UE_SMALL_NUMBER)
		{
			SuppressionRatio = State.Suppression / State.StopSuppression;
		}
		Delta = Context.POV->Rotation.RotateVector(State.StopOffset) * Fade * SuppressionRatio;
	}
	else
	{
		Delta = FMath::Lerp(Context.POV->Rotation.RotateVector(State.OffsetFrom), Delta, FMath::SmoothStep(0.0f, 1.0f, Blend));
	}
	TerScreenEffectPrivate::MoveWithCollision(Context, Context.POV->Location + Delta, CollisionSweepRadius);
}

void UTerScreenEffectOffset::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(Curve);
}

void UTerScreenEffectAlign::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
	if (!Context.bApplyAlign || State.IsStopping() || State.Weight <= UE_SMALL_NUMBER
		|| !TerScreenEffectPrivate::Accepts(Context, TerCameraTags::EffectType_Align))
	{
		return;
	}
	APlayerController* Controller = Context.Controller;
	const APawn* Pawn = Context.Playback->Target.Get();
	if (!Controller || !Pawn)
	{
		return;
	}
	Context.bBlockLook |= bBlockLookInput;
	float Progress = State.Sample;
	if (Curve)
	{
		Progress = FMath::Clamp(TerScreenEffectPrivate::Sample(Curve, State.Sample), 0.0f, 1.0f);
	}
	if (Progress > State.PreviousProgress)
	{
		const float Step = (Progress - State.PreviousProgress) / FMath::Max(1.0f - State.PreviousProgress, UE_SMALL_NUMBER);
		const FRotator Current = Controller->GetControlRotation();
		FRotator Target = Current;
		if (YawSource == ETerCameraAlignYaw::OwnerForward)
		{
			Target.Yaw = Pawn->GetActorRotation().Yaw + YawOffset;
		}
		if (bAlignPitch)
		{
			Target.Pitch = Pitch;
		}
		Controller->SetControlRotation((Current + (Target - Current).GetNormalized()
			* FMath::Clamp(Step * State.Weight, 0.0f, 1.0f)).GetNormalized());
	}
	State.PreviousProgress = FMath::Max(State.PreviousProgress, Progress);
}

void UTerScreenEffectAlign::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(Curve);
}

FTerScreenEffectHandle UTerScreenEffectFunctions::PlayScreenEffect(const FTerScreenEffectRequest& Request)
{
	if (Request.Target)
	{
		const APlayerController* Controller = Cast<APlayerController>(Request.Target->GetController());
		if (Controller)
		{
			if (ATerPlayerCameraManager* Camera = Cast<ATerPlayerCameraManager>(Controller->PlayerCameraManager))
			{
				return Camera->PlayScreenEffect(Request);
			}
		}
	}
	return FTerScreenEffectHandle();
}

void UTerScreenEffectFunctions::StopScreenEffect(FTerScreenEffectHandle Handle)
{
	if (ATerPlayerCameraManager* Camera = Handle.Camera.Get())
	{
		Camera->StopScreenEffect(Handle);
	}
}

#if WITH_EDITOR
EDataValidationResult UTerScreenEffectLibrary::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	auto Error = [&Context, &Result](const FString& Message)
	{
		Context.AddError(FText::FromString(Message));
		Result = EDataValidationResult::Invalid;
	};
	TSet<FGameplayTag> Visiting;
	TSet<FGameplayTag> Visited;
	TFunction<void(FGameplayTag)> Visit = [&](FGameplayTag Tag)
	{
		if (Visiting.Contains(Tag))
		{
			Error(FString::Printf(TEXT("Entry reference cycle at %s"), *Tag.ToString()));
			return;
		}
		if (Visited.Contains(Tag))
		{
			return;
		}
		const FTerScreenEffectEntry* Entry = Entries.Find(Tag);
		if (!Entry)
		{
			Error(FString::Printf(TEXT("Missing referenced entry %s"), *Tag.ToString()));
			return;
		}
		Visiting.Add(Tag);
		for (const UTerScreenEffectElement* Element : Entry->Elements)
		{
			if (const UTerScreenEffectEntryReference* Reference = Cast<UTerScreenEffectEntryReference>(Element))
			{
				if (!Reference->EntryTag.IsValid() || !Entries.Contains(Reference->EntryTag))
				{
					Error(FString::Printf(TEXT("%s: missing or empty referenced entry '%s'."),
						*Tag.ToString(), *Reference->EntryTag.ToString()));
				}
				else
				{
					Visit(Reference->EntryTag);
				}
			}
		}
		Visiting.Remove(Tag);
		Visited.Add(Tag);
	};
	if (!FMath::IsFinite(MinimumFOV) || !FMath::IsFinite(MaximumFOV)
		|| MinimumFOV < 1.0f || MaximumFOV > 179.0f || MinimumFOV > MaximumFOV)
	{
		Error(TEXT("MinimumFOV must not exceed MaximumFOV."));
	}
	for (const auto& Pair : Entries)
	{
		const FString Prefix = Pair.Key.ToString();
		if (Pair.Key == TerCameraTags::ScreenEffect || !Pair.Key.MatchesTag(TerCameraTags::ScreenEffect))
		{
			Error(Prefix + TEXT(": expected a child of Ter.ScreenEffect."));
		}
		if (Pair.Value.Elements.IsEmpty())
		{
			Error(Prefix + TEXT(": empty entry."));
		}
		Visit(Pair.Key);
		for (const UTerScreenEffectElement* Element : Pair.Value.Elements)
		{
			if (!Element)
			{
				Error(Prefix + TEXT(": missing element."));
				continue;
			}
			TArray<const UCurveFloat*> ElementCurves;
			Element->GetCurves(ElementCurves);
			ElementCurves.Add(Element->StartCurve);
			for (const UCurveFloat* Curve : ElementCurves)
			{
				if (Curve && Curve->FloatCurve.GetNumKeys() == 0)
				{
					Error(Prefix + TEXT(": assigned curve has no keys."));
				}
			}
			if (!FMath::IsFinite(Element->StartDelay) || Element->StartDelay < 0.0f
				|| !FMath::IsFinite(Element->StopBlendTime) || Element->StopBlendTime < 0.0f
				|| !FMath::IsFinite(Element->StrengthMultiplier) || Element->StrengthMultiplier < 0.0f)
			{
				Error(Prefix + TEXT(": invalid delay, stop blend or strength."));
			}
			if (Element->LengthMode != ETerScreenEffectLength::Persistent)
			{
				if (!FMath::IsFinite(Element->FixedDuration) || Element->FixedDuration <= 0.0f)
				{
					Error(Prefix + TEXT(": fixed/fallback duration must be positive; no curve-duration inference."));
				}
			}
			else
			{
				if (!FMath::IsFinite(Element->LoopPeriod) || Element->LoopPeriod <= 0.0f
					|| !FMath::IsFinite(Element->StartDuration) || Element->StartDuration < 0.0f)
				{
					Error(Prefix + TEXT(": persistent playback requires an explicit positive period and nonnegative start duration."));
				}
				TArray<const UCurveFloat*> Curves;
				Element->GetCurves(Curves);
				for (const UCurveFloat* Curve : Curves)
				{
					if (Curve && !FMath::IsNearlyEqual(TerScreenEffectPrivate::Sample(Curve, 0.0f), TerScreenEffectPrivate::Sample(Curve, 1.0f)))
					{
						Context.AddWarning(FText::FromString(Prefix + TEXT(": loop curve endpoints differ; visible seam possible.")));
					}
				}
				if (Element->StopBlendTime <= 0.0f)
				{
					Context.AddWarning(FText::FromString(Prefix + TEXT(": persistent effect has no stop blend.")));
				}
				if (Element->StartCurve && (!FMath::IsNearlyZero(TerScreenEffectPrivate::Sample(Element->StartCurve, 0.0f))
					|| !FMath::IsNearlyEqual(TerScreenEffectPrivate::Sample(Element->StartCurve, 1.0f), 1.0f)))
				{
					Context.AddWarning(FText::FromString(Prefix + TEXT(": start envelope should begin at 0 and end at 1.")));
				}
			}
			if (const UTerScreenEffectFOV* FOV = Cast<UTerScreenEffectFOV>(Element))
			{
				if (!FOV->Curve)
				{
					Error(Prefix + TEXT(": FOV curve is missing."));
				}
			}
			if (const UTerScreenEffectShake* Shake = Cast<UTerScreenEffectShake>(Element))
			{
				if (!Shake->ShakeClass)
				{
					Error(Prefix + TEXT(": shake class is missing."));
				}
			}
			if (const UTerScreenEffectZoom* Zoom = Cast<UTerScreenEffectZoom>(Element))
			{
				if (!Zoom->DollyCurve && !Zoom->RotationWeightCurve)
				{
					Error(Prefix + TEXT(": Zoom needs a dolly or rotation curve."));
				}
			}
			if (const UTerScreenEffectAlign* Align = Cast<UTerScreenEffectAlign>(Element))
			{
				if (Align->YawSource != ETerCameraAlignYaw::OwnerForward && !Align->bAlignPitch)
				{
					Context.AddWarning(FText::FromString(Prefix + TEXT(": Align has neither owner-forward yaw nor pitch alignment.")));
				}
			}
			if (const UTerScreenEffectEntryReference* Reference = Cast<UTerScreenEffectEntryReference>(Element))
			{
				const FTerScreenEffectEntry* ChildEntry = Entries.Find(Reference->EntryTag);
				float AvailableLength = Reference->ResolveDuration(0.0f);
				if (Reference->LengthMode == ETerScreenEffectLength::Persistent)
				{
					AvailableLength = Reference->LoopPeriod;
				}
				if (ChildEntry && FMath::IsFinite(AvailableLength) && AvailableLength > 0.0f)
				{
					for (const UTerScreenEffectElement* Child : ChildEntry->Elements)
					{
						if (!Child)
						{
							continue;
						}
						const float ChildLength = Child->ResolveDuration(AvailableLength);
						if (Child->LengthMode == ETerScreenEffectLength::Persistent || Child->StartDelay + ChildLength > AvailableLength + UE_KINDA_SMALL_NUMBER)
						{
							Context.AddWarning(FText::FromString(FString::Printf(
								TEXT("%s -> %s: child %s exceeds the reference length %.3fs (authored fallback/period); it will be cut or restarted."),
								*Prefix, *Reference->EntryTag.ToString(), *Child->GetName(), AvailableLength)));
						}
					}
				}
			}
		}
	}
	if (Result == EDataValidationResult::NotValidated)
	{
		Result = EDataValidationResult::Valid;
	}
	return Result;
}
#endif
