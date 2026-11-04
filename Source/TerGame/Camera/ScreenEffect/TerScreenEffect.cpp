#include "Camera/ScreenEffect/TerScreenEffect.h"

#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/ScreenEffect/TerScreenEffectPostProcess.h"
#include "Camera/ScreenEffect/TerScreenEffectSpecialized.h"
#include "Camera/TerCameraComponent.h"
#include "Camera/TerCameraCollision.h"
#include "Camera/TerCameraTags.h"
#include "Camera/TerPlayerCameraManager.h"
#include "Camera/CameraShakeBase.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

float TerScreenEffect::EvaluateCurve(const UCurveFloat* Curve, const float ElapsedTime, const float Duration)
{
	if (!Curve)
	{
		return 0.0f;
	}

	float MinimumTime = 0.0f;
	float MaximumTime = 0.0f;
	Curve->FloatCurve.GetTimeRange(MinimumTime, MaximumTime);
	const float PlaybackAlpha = Duration > 0.0f
		? FMath::Clamp(ElapsedTime / Duration, 0.0f, 1.0f)
		: 0.0f;
	return Curve->GetFloatValue(FMath::Lerp(MinimumTime, MaximumTime, PlaybackAlpha));
}

namespace TerScreenEffectPrivate
{
	float Sample(const UCurveFloat* Curve, float Progress)
	{
		return TerScreenEffect::EvaluateCurve(Curve, Progress, 1.0f);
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

bool UTerScreenEffectElement::HasChannelDefinedDuration() const
{
	return bChannelDefinesDuration;
}

ETerScreenEffectLength UTerScreenEffectElement::GetLengthMode() const
{
	return LengthMode;
}

TSubclassOf<UTerScreenEffectChannel> UTerScreenEffectElement::GetChannelClass() const
{
	return nullptr;
}

float UTerScreenEffectElement::ResolveDuration(float RequestDuration) const
{
	if (GetLengthMode() == ETerScreenEffectLength::Persistent)
	{
		return 0.0f;
	}
	if (GetLengthMode() == ETerScreenEffectLength::Request && RequestDuration > 0.0f)
	{
		return RequestDuration;
	}
	return FixedDuration;
}

float UTerScreenEffectElement::GetOutputWeight(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) const
{
	if (bApplyRadiusAttenuation)
	{
		return State.Weight * Context.RadiusAttenuation;
	}
	return State.Weight;
}

void UTerScreenEffectElement::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
}

void UTerScreenEffectElement::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
}

void UTerScreenEffectElement::GetMaterials(TArray<UMaterialInterface*>& OutMaterials) const
{
}

void UTerScreenEffectFOV::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
	Context.POV->FOV += TerScreenEffectPrivate::Sample(Curve, State.Sample) * Strength * GetOutputWeight(Context, State);
}

void UTerScreenEffectFOV::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(Curve);
}

void UTerScreenEffectZoom::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
	const FRotator BaseRotation = Context.POV->Rotation;
	const float Dolly = TerScreenEffectPrivate::Sample(DollyCurve, State.Sample) * DollyDistance * GetOutputWeight(Context, State);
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
			Context.POV->Rotation = FQuat::Slerp(Base, Target,
				FMath::Clamp(Alpha * CurveWeight * GetOutputWeight(Context, State), 0.0f, 1.0f)).Rotator();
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
	if (GetLengthMode() == ETerScreenEffectLength::Persistent && State.LastLoop != State.ShakeLoop && !State.IsStopping())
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
		State.Shake->UpdateAndApplyCameraShake(Context.DeltaTime, Scale * GetOutputWeight(Context, State), *Context.POV);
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
	const float Weight = CurveWeight * GetOutputWeight(Context, State) * State.Suppression;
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
	if (!Context.bApplyAlign || State.IsStopping() || GetOutputWeight(Context, State) <= UE_SMALL_NUMBER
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
			* FMath::Clamp(Step * GetOutputWeight(Context, State), 0.0f, 1.0f)).GetNormalized());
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

float UTerScreenEffectFunctions::CalculateRadiusAttenuation(float Distance, float InnerRadius, float OuterRadius)
{
	if (!FMath::IsFinite(Distance) || !FMath::IsFinite(InnerRadius) || !FMath::IsFinite(OuterRadius)
		|| Distance < 0.0f || InnerRadius < 0.0f || OuterRadius < InnerRadius)
	{
		return 0.0f;
	}
	if (Distance <= InnerRadius)
	{
		return 1.0f;
	}
	if (Distance >= OuterRadius)
	{
		return 0.0f;
	}
	return 1.0f - (Distance - InnerRadius) / (OuterRadius - InnerRadius);
}

void UTerScreenEffectFunctions::PlayScreenEffectInRadius(const UObject* WorldContextObject, FGameplayTag EntryTag,
	FVector Location, float InnerRadius, float OuterRadius, AActor* Instigator)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World || !World->IsGameWorld() || Location.ContainsNaN()
		|| CalculateRadiusAttenuation(0.0f, InnerRadius, OuterRadius) <= 0.0f)
	{
		return;
	}
	// One event-time broadcast; each receiving camera owns local/Target admission.
	for (FConstPlayerControllerIterator Iterator = World->GetPlayerControllerIterator(); Iterator; ++Iterator)
	{
		const APlayerController* Controller = Iterator->Get();
		ATerPlayerCameraManager* Camera = Controller ? Cast<ATerPlayerCameraManager>(Controller->PlayerCameraManager) : nullptr;
		if (Camera)
		{
			Camera->PlayScreenEffectInRadius(EntryTag, Location, InnerRadius, OuterRadius, Instigator);
		}
	}
}

void UTerScreenEffectFunctions::StopScreenEffect(FTerScreenEffectHandle Handle)
{
	if (ATerPlayerCameraManager* Camera = Handle.Camera.Get())
	{
		Camera->StopScreenEffect(Handle);
	}
}

FGameplayTag UTerScreenEffectLibrary::ResolveHitEntry(FGameplayTag AttackStage, const bool bRegenerativeArmor) const
{
	if (bRegenerativeArmor)
	{
		// 재생 장갑이 받은 피격은 Hit.RegenArmor.*를 먼저 찾고, 없으면 일반 Hit.* 엔트리로 폴백한다.
		const FGameplayTag RegenerativeArmorEntry = ResolveHitFamilyEntry(AttackStage,
			TerCameraTags::ScreenEffect_Player_Hit_RegenArmor_Light.GetTag().RequestDirectParent());
		if (RegenerativeArmorEntry.IsValid())
		{
			return RegenerativeArmorEntry;
		}
	}
	return ResolveHitFamilyEntry(AttackStage, TerCameraTags::ScreenEffect_Player_Hit_Light.GetTag().RequestDirectParent());
}

FGameplayTag UTerScreenEffectLibrary::ResolveHitFamilyEntry(FGameplayTag AttackStage, const FGameplayTag Family) const
{
	const FString ReactionPrefix(TEXT("Ter.Combat.Reaction."));
	const FString FamilyPrefix = Family.ToString() + TEXT(".");
	const auto FamilyTag = [&ReactionPrefix, &FamilyPrefix](const FString& StageName)
	{
		return FGameplayTag::RequestGameplayTag(FName(*(FamilyPrefix + StageName.RightChop(ReactionPrefix.Len()))), false);
	};

	if (AttackStage == TerCombatGameplayTags::Reaction_Large
		&& !Entries.Contains(FamilyTag(TerCombatGameplayTags::Reaction_Large.GetTag().ToString())))
	{
		AttackStage = TerCombatGameplayTags::Reaction_Medium;
	}
	FString StageName = AttackStage.ToString();
	if (!StageName.StartsWith(ReactionPrefix) || StageName == ReactionPrefix + TEXT("None"))
	{
		const FGameplayTag Light = FamilyTag(TerCombatGameplayTags::Reaction_Light.GetTag().ToString());
		return Entries.Contains(Light) ? Light : FGameplayTag();
	}

	FGameplayTag Candidate = FamilyTag(StageName);
	// An unregistered variant can still fall back to its registered attack parent.
	while (!Candidate.IsValid() && AttackStage.IsValid())
	{
		AttackStage = AttackStage.RequestDirectParent();
		StageName = AttackStage.ToString();
		if (!StageName.StartsWith(ReactionPrefix))
		{
			return FGameplayTag();
		}
		Candidate = FamilyTag(StageName);
	}
	const FGameplayTag HitRoot = TerCameraTags::ScreenEffect_Player_Hit_Light.GetTag().RequestDirectParent();
	while (Candidate.IsValid() && Candidate != HitRoot)
	{
		if (Entries.Contains(Candidate))
		{
			return Candidate;
		}
		Candidate = Candidate.RequestDirectParent();
	}
	return FGameplayTag();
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
			if (!Element->HasChannelDefinedDuration())
			{
				ElementCurves.Add(Element->StartCurve);
			}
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
			if (Element->GetLengthMode() != ETerScreenEffectLength::Persistent)
			{
				if (!FMath::IsFinite(Element->ResolveDuration(0.0f)) || Element->ResolveDuration(0.0f) <= 0.0f)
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
				// 커브 에디터에서 키를 끌면 끝값에 미세한 오차가 남으므로 경고는 눈에 띄는 차이만 잡는다.
				if (Element->StartCurve && (!FMath::IsNearlyZero(TerScreenEffectPrivate::Sample(Element->StartCurve, 0.0f), UE_KINDA_SMALL_NUMBER)
					|| !FMath::IsNearlyEqual(TerScreenEffectPrivate::Sample(Element->StartCurve, 1.0f), 1.0f, UE_KINDA_SMALL_NUMBER)))
				{
					Context.AddWarning(FText::FromString(Prefix + TEXT(": start envelope should begin at 0 and end at 1.")));
				}
			}
			if (const UTerScreenEffectDashScreen* Dash = Cast<UTerScreenEffectDashScreen>(Element))
			{
				if (!IsValid(Dash->Material) || !Dash->Material->IsPostProcessMaterial())
				{
					Error(Prefix + TEXT(": DashScreen requires a post-process material."));
				}
				if (!FMath::IsFinite(Dash->Profile.Blur.Duration) || !FMath::IsFinite(Dash->Profile.Chromatic.Duration)
					|| Dash->Profile.Blur.Duration < 0.0f || Dash->Profile.Chromatic.Duration < 0.0f
					|| FMath::Max(Dash->Profile.Blur.Duration, Dash->Profile.Chromatic.Duration) <= 0.0f
					|| !FMath::IsFinite(Dash->Profile.Blur.Strength) || Dash->Profile.Blur.Strength < 0.0f
					|| !FMath::IsFinite(Dash->Profile.Chromatic.Strength) || Dash->Profile.Chromatic.Strength < 0.0f)
				{
					Error(Prefix + TEXT(": DashScreen requires valid channel durations and strengths."));
				}
			}
			if (const UTerScreenEffectDodgeWorldScan* Scan = Cast<UTerScreenEffectDodgeWorldScan>(Element))
			{
				if (Scan->GetLengthMode() == ETerScreenEffectLength::Persistent)
				{
					Error(Prefix + TEXT(": DodgeWorldScan supports Fixed or Request duration only."));
				}
				const FTerDodgeWorldScanSettings& Settings = Scan->Settings;
				if (Settings.bEnabled && (!IsValid(Settings.Material) || !Settings.Material->IsPostProcessMaterial()
					|| !FMath::IsFinite(Settings.RadiusMeters) || Settings.RadiusMeters <= 0.0f
					|| !FMath::IsFinite(Settings.ExpandDuration) || Settings.ExpandDuration < 0.0f
					|| !FMath::IsFinite(Settings.FadeOutDuration) || Settings.FadeOutDuration < 0.0f))
				{
					Error(Prefix + TEXT(": enabled DodgeWorldScan requires a PP material, radius and valid timing."));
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
			if (const UTerScreenEffectPostProcess* PostProcess = Cast<UTerScreenEffectPostProcess>(Element))
			{
				if (!PostProcess->Settings.WeightedBlendables.Array.IsEmpty())
				{
					Error(Prefix + TEXT(": PP value elements cannot contain blendables; use a PP material element."));
				}
			}
			if (const UTerScreenEffectPostProcessMaterial* PostProcessMaterial = Cast<UTerScreenEffectPostProcessMaterial>(Element))
			{
				const UMaterialInterface* Material = PostProcessMaterial->Material;
				if (!Material || !Material->IsPostProcessMaterial())
				{
					Error(Prefix + TEXT(": PP material is missing or is not a post-process material."));
				}
				TSet<FName> Names;
				for (const FTerScreenEffectScalarParameter& Parameter : PostProcessMaterial->Parameters)
				{
					if (Parameter.Name.IsNone() || Names.Contains(Parameter.Name) || !Parameter.Curve)
					{
						Error(Prefix + TEXT(": PP scalar parameters need unique nonempty names and curves."));
					}
					float DefaultValue = 0.0f;
					if (Material && !Parameter.Name.IsNone()
						&& !Material->GetScalarParameterValue(FMaterialParameterInfo(Parameter.Name), DefaultValue))
					{
						Error(Prefix + TEXT(": PP scalar parameter does not exist: ") + Parameter.Name.ToString());
					}
					Names.Add(Parameter.Name);
				}
			}
			if (const UTerScreenEffectEntryReference* Reference = Cast<UTerScreenEffectEntryReference>(Element))
			{
				const FTerScreenEffectEntry* ChildEntry = Entries.Find(Reference->EntryTag);
				if (!Reference->bApplyRadiusAttenuation)
				{
					Context.AddWarning(FText::FromString(FString::Printf(
						TEXT("%s: reference %s ignores bApplyRadiusAttenuation; radius attenuation is applied only by child output elements (D27)."),
						*Prefix, *Reference->GetName())));
				}

				float AvailableLength = Reference->ResolveDuration(0.0f);
				if (Reference->GetLengthMode() == ETerScreenEffectLength::Persistent)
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
						if (Child->GetLengthMode() == ETerScreenEffectLength::Persistent || Child->StartDelay + ChildLength > AvailableLength + UE_KINDA_SMALL_NUMBER)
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
