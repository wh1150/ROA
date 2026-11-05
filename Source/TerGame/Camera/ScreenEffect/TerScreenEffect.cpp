#include "Camera/ScreenEffect/TerScreenEffect.h"

#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/ScreenEffect/TerScreenEffectPostProcess.h"
#include "Camera/ScreenEffect/TerScreenEffectSpecialized.h"
#include "Camera/TerCameraComponent.h"
#include "Camera/TerCameraCollision.h"
#include "Camera/TerCameraTags.h"
#include "Camera/TerPlayerCameraManager.h"
#include "Camera/CameraShakeBase.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameplayTagsManager.h"
#include "Components/CapsuleComponent.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Player/Component/TerLockOnComponent.h"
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
	FVector FocusLocation = FVector::ZeroVector;
	const bool bHasFocus = Context.GetFocusLocation(FocusSource, FocusLocation);
	float Distance = DollyDistance;
	float MaximumAdvance = TNumericLimits<float>::Max();
	const bool bRatioMode = DistanceMode == ETerScreenEffectZoomDistance::FocusRatio;
	if (bRatioMode)
	{
		Distance = 0.0f;
		if (bHasFocus)
		{
			const float FocusDistance = FVector::Distance(Context.POV->Location, FocusLocation);
			Distance = FocusDistance * DollyRatio;
			MaximumAdvance = FMath::Max(0.0f, FocusDistance - MinimumFocusDistance);
		}
	}
	const float Dolly = FMath::Min(MaximumAdvance,
		TerScreenEffectPrivate::Sample(DollyCurve, State.Sample) * Distance * GetOutputWeight(Context, State));
	if (Dolly != 0.0f)
	{
		const FVector Desired = Context.POV->Location + BaseRotation.Vector() * Dolly;
		TerScreenEffectPrivate::MoveWithCollision(Context, Desired, CollisionSweepRadius);
	}

	if (bSkipRotationWhileLockedOn)
	{
		const ATerCharacter* Character = Cast<ATerCharacter>(Context.GetTargetPawn());
		const UTerLockOnComponent* LockOn = Character ? Character->GetLockOnComponent() : nullptr;
		if (LockOn && LockOn->IsLockedOn())
		{
			return;
		}
	}

	FVector LookAt = FVector::ZeroVector;
	bool bHasLookAt = false;
	if (RotationTarget == ETerScreenEffectZoomRotation::Focus)
	{
		bHasLookAt = bHasFocus;
		LookAt = FocusLocation;
	}
	else if (const AActor* Instigator = Context.Playback->Instigator.Get())
	{
		bHasLookAt = true;
		LookAt = Instigator->GetActorLocation();
	}
	if (bHasLookAt)
	{
		const FVector Direction = LookAt - Context.POV->Location;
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

bool FTerScreenEffectLibrarySet::Build(const TArray<UTerScreenEffectLibrary*>& Libraries, TArray<FText>& Errors)
{
	Owners.Reset();
	HitEntries.Reset();
	RegenerativeArmorEntries.Reset();
	AttackEntries.Reset();
	const int32 InitialErrors = Errors.Num();
	for (UTerScreenEffectLibrary* Library : Libraries)
	{
		if (!IsValid(Library))
		{
			Errors.Add(FText::FromString(TEXT("Missing screen-effect library.")));
			continue;
		}
		if (!Library->OwnedTagRoot.MatchesTag(TerCameraTags::ScreenEffect))
		{
			Errors.Add(FText::FromString(FString::Printf(TEXT("%s: OwnedTagRoot must be Ter.ScreenEffect or a child."), *Library->GetPathName())));
		}
		for (const auto& Pair : Library->Entries)
		{
			if (Pair.Key == Library->OwnedTagRoot || !Pair.Key.MatchesTag(Library->OwnedTagRoot))
			{
				Errors.Add(FText::FromString(FString::Printf(TEXT("%s: %s is outside OwnedTagRoot %s."),
					*Library->GetPathName(), *Pair.Key.ToString(), *Library->OwnedTagRoot.ToString())));
			}
			if (const TObjectPtr<UTerScreenEffectLibrary>* Existing = Owners.Find(Pair.Key))
			{
				Errors.Add(FText::FromString(FString::Printf(TEXT("Duplicate entry %s in %s and %s."),
					*Pair.Key.ToString(), *(*Existing)->GetPathName(), *Library->GetPathName())));
			}
			else
			{
				Owners.Add(Pair.Key, Library);
			}
		}
	}
	if (Errors.Num() != InitialErrors)
	{
		// Never choose a winner for ambiguous or incorrectly owned tags.
		Owners.Reset();
		return false;
	}

	// Build custom reaction-variant mappings once, never concatenate tag strings on a hit.
	const FString HitPrefix(TEXT("Ter.ScreenEffect.Player.Hit."));
	const FString ArmorPrefix(TEXT("Ter.ScreenEffect.Player.Hit.RegenArmor."));
	for (const auto& Pair : Owners)
	{
		const FString Name = Pair.Key.ToString();
		const bool bArmor = Name.StartsWith(ArmorPrefix);
		const FString& Prefix = bArmor ? ArmorPrefix : HitPrefix;
		if (Name.StartsWith(Prefix))
		{
			const FGameplayTag Stage = FGameplayTag::RequestGameplayTag(
				FName(*(TEXT("Ter.Combat.Reaction.") + Name.RightChop(Prefix.Len()))), false);
			if (Stage.IsValid())
			{
				TMap<FGameplayTag, FGameplayTag>& Mapping = bArmor ? RegenerativeArmorEntries : HitEntries;
				Mapping.Add(Stage, Pair.Key);
			}
		}
	}

	// Resolve the finite, registered reaction taxonomy once; hits only perform exact map lookups.
	const FGameplayTagContainer Stages = UGameplayTagsManager::Get().RequestGameplayTagChildren(
		TerCombatGameplayTags::Reaction_Light.GetTag().RequestDirectParent());
	TMap<FGameplayTag, FGameplayTag> ResolvedHits;
	TMap<FGameplayTag, FGameplayTag> ResolvedArmorHits;
	for (const FGameplayTag Stage : Stages)
	{
		ResolvedHits.Add(Stage, ResolveHitFamilyEntry(Stage, false));
		ResolvedArmorHits.Add(Stage, ResolveHitFamilyEntry(Stage, true));
	}
	HitEntries = MoveTemp(ResolvedHits);
	RegenerativeArmorEntries = MoveTemp(ResolvedArmorHits);

	// Attack has its own fixed table: missing tiers descend before the legacy parent fallback.
	const FGameplayTag AttackStages[] =
	{
		TerCombatGameplayTags::Reaction_Light,
		TerCombatGameplayTags::Reaction_Medium,
		TerCombatGameplayTags::Reaction_Large,
		TerCombatGameplayTags::Reaction_Falldown
	};
	FGameplayTag AttackTierEntries[] =
	{
		TerCameraTags::ScreenEffect_Player_Attack_Hit_Light,
		TerCameraTags::ScreenEffect_Player_Attack_Hit_Medium,
		TerCameraTags::ScreenEffect_Player_Attack_Hit_Large,
		TerCameraTags::ScreenEffect_Player_Attack_Hit_Falldown
	};
	FGameplayTag FallbackEntry;
	if (FindEntry(TerCameraTags::ScreenEffect_Player_Attack_Hit))
	{
		FallbackEntry = TerCameraTags::ScreenEffect_Player_Attack_Hit;
	}
	for (FGameplayTag& TierEntry : AttackTierEntries)
	{
		// Disabled entries remain selected; Play rejects them without falling back.
		if (FindEntry(TierEntry))
		{
			FallbackEntry = TierEntry;
		}
		TierEntry = FallbackEntry;
	}
	for (const FGameplayTag Stage : Stages)
	{
		FGameplayTag Entry = AttackTierEntries[0];
		for (int32 Tier = 0; Tier < UE_ARRAY_COUNT(AttackStages); ++Tier)
		{
			if (Stage.MatchesTag(AttackStages[Tier]))
			{
				Entry = AttackTierEntries[Tier];
				break;
			}
		}
		AttackEntries.Add(Stage, Entry);
	}
	return true;
}

const FTerScreenEffectEntry* FTerScreenEffectLibrarySet::FindEntry(FGameplayTag Tag, UTerScreenEffectLibrary** OutLibrary) const
{
	const TObjectPtr<UTerScreenEffectLibrary>* Owner = Owners.Find(Tag);
	UTerScreenEffectLibrary* Library = Owner ? Owner->Get() : nullptr;
	if (OutLibrary)
	{
		*OutLibrary = Library;
	}
	return IsValid(Library) ? Library->Entries.Find(Tag) : nullptr;
}

FGameplayTag FTerScreenEffectLibrarySet::ResolveHitEntry(FGameplayTag AttackStage, bool bRegenerativeArmor) const
{
	if (bRegenerativeArmor)
	{
		const FGameplayTag* ArmorEntry = RegenerativeArmorEntries.Find(AttackStage);
		if (!ArmorEntry)
		{
			ArmorEntry = RegenerativeArmorEntries.Find(TerCombatGameplayTags::Reaction_Light);
		}
		if (ArmorEntry && ArmorEntry->IsValid() && FindEntry(*ArmorEntry))
		{
			return *ArmorEntry;
		}
	}
	const FGameplayTag* Entry = HitEntries.Find(AttackStage);
	if (!Entry)
	{
		Entry = HitEntries.Find(TerCombatGameplayTags::Reaction_Light);
	}
	return Entry && FindEntry(*Entry) ? *Entry : FGameplayTag();
}

FGameplayTag FTerScreenEffectLibrarySet::ResolveAttackEntry(FGameplayTag AttackStage) const
{
	const FGameplayTag* Entry = AttackEntries.Find(AttackStage);
	if (!Entry)
	{
		Entry = AttackEntries.Find(TerCombatGameplayTags::Reaction_Light);
	}
	return Entry ? *Entry : FGameplayTag();
}

FGameplayTag FTerScreenEffectLibrarySet::ResolveHitFamilyEntry(FGameplayTag AttackStage, bool bRegenerativeArmor) const
{
	const TMap<FGameplayTag, FGameplayTag>& Mapping = bRegenerativeArmor ? RegenerativeArmorEntries : HitEntries;
	if (AttackStage == TerCombatGameplayTags::Reaction_Large && !Mapping.Contains(AttackStage))
	{
		AttackStage = TerCombatGameplayTags::Reaction_Medium;
	}
	const FGameplayTag ReactionRoot = TerCombatGameplayTags::Reaction_Light.GetTag().RequestDirectParent();
	if (AttackStage == TerCombatGameplayTags::Reaction_None || AttackStage == ReactionRoot || !AttackStage.MatchesTag(ReactionRoot))
	{
		AttackStage = TerCombatGameplayTags::Reaction_Light;
		const FGameplayTag* Entry = Mapping.Find(AttackStage);
		return Entry && FindEntry(*Entry) ? *Entry : FGameplayTag();
	}
	while (AttackStage.IsValid() && AttackStage != ReactionRoot)
	{
		if (const FGameplayTag* Entry = Mapping.Find(AttackStage))
		{
			if (FindEntry(*Entry))
			{
				return *Entry;
			}
		}
		AttackStage = AttackStage.RequestDirectParent();
	}
	if (bRegenerativeArmor)
	{
		const FGameplayTag FamilyRoot = TerCameraTags::ScreenEffect_Player_Hit_RegenArmor_Light.GetTag().RequestDirectParent();
		if (FindEntry(FamilyRoot))
		{
			return FamilyRoot;
		}
	}
	return FGameplayTag();
}

#if WITH_EDITOR
void FTerScreenEffectLibrarySet::ValidateReferences(FDataValidationContext& Context) const
{
	TSet<FGameplayTag> Visiting;
	TSet<FGameplayTag> Visited;
	TFunction<void(FGameplayTag)> Visit = [&](FGameplayTag Tag)
	{
		if (Visiting.Contains(Tag))
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("Cross-library entry reference cycle at %s."), *Tag.ToString())));
			return;
		}
		if (Visited.Contains(Tag))
		{
			return;
		}
		UTerScreenEffectLibrary* Owner = nullptr;
		const FTerScreenEffectEntry* Entry = FindEntry(Tag, &Owner);
		if (!Entry)
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("Missing referenced entry %s in configured libraries."), *Tag.ToString())));
			return;
		}
		Visiting.Add(Tag);
		for (const UTerScreenEffectElement* Element : Entry->Elements)
		{
			const UTerScreenEffectEntryReference* Reference = Cast<UTerScreenEffectEntryReference>(Element);
			if (!Reference)
			{
				continue;
			}
			Visit(Reference->EntryTag);
			UTerScreenEffectLibrary* ChildOwner = nullptr;
			const FTerScreenEffectEntry* ChildEntry = FindEntry(Reference->EntryTag, &ChildOwner);
			const float Length = Reference->GetLengthMode() == ETerScreenEffectLength::Persistent
				? Reference->LoopPeriod : Reference->ResolveDuration(0.0f);
			if (ChildEntry && ChildOwner != Owner && FMath::IsFinite(Length) && Length > 0.0f)
			{
				for (const UTerScreenEffectElement* Child : ChildEntry->Elements)
				{
					if (Child && (Child->GetLengthMode() == ETerScreenEffectLength::Persistent
						|| Child->StartDelay + Child->ResolveDuration(Length) > Length + UE_KINDA_SMALL_NUMBER))
					{
						Context.AddWarning(FText::FromString(FString::Printf(
							TEXT("%s -> %s: child %s exceeds reference length %.3fs; it will be cut or restarted."),
							*Tag.ToString(), *Reference->EntryTag.ToString(), *Child->GetName(), Length)));
					}
				}
			}
		}
		Visiting.Remove(Tag);
		Visited.Add(Tag);
	};
	for (const auto& Pair : Owners)
	{
		Visit(Pair.Key);
	}
}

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
				if (!Reference->EntryTag.IsValid())
				{
					Error(FString::Printf(TEXT("%s: missing or empty referenced entry '%s'."),
						*Tag.ToString(), *Reference->EntryTag.ToString()));
				}
				else if (Entries.Contains(Reference->EntryTag))
				{
					Visit(Reference->EntryTag);
				}
				else if (Reference->EntryTag == TerCameraTags::ScreenEffect
					|| !Reference->EntryTag.MatchesTag(TerCameraTags::ScreenEffect))
				{
					Error(FString::Printf(TEXT("%s: invalid referenced entry %s."),
						*Tag.ToString(), *Reference->EntryTag.ToString()));
				}
				// External references are checked against the complete configured set in Settings.
			}
		}
		Visiting.Remove(Tag);
		Visited.Add(Tag);
	};
	if (!OwnedTagRoot.MatchesTag(TerCameraTags::ScreenEffect))
	{
		Error(TEXT("OwnedTagRoot must be Ter.ScreenEffect or a child."));
	}
	for (const auto& Pair : Entries)
	{
		const FString Prefix = Pair.Key.ToString();
		if (Pair.Key == OwnedTagRoot || !Pair.Key.MatchesTag(OwnedTagRoot))
		{
			Error(Prefix + TEXT(": expected a strict child of OwnedTagRoot."));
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
				if (Zoom->DistanceMode == ETerScreenEffectZoomDistance::FocusRatio
					&& (!FMath::IsFinite(Zoom->DollyRatio) || Zoom->DollyRatio < 0.0f
						|| !FMath::IsFinite(Zoom->MinimumFocusDistance) || Zoom->MinimumFocusDistance < 0.0f))
				{
					Error(Prefix + TEXT(": focus Zoom ratio and minimum distance must be finite and nonnegative."));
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
				FLinearColor DefaultFocus;
				if (Material && !PostProcessMaterial->FocusParameterName.IsNone()
					&& !Material->GetVectorParameterValue(FMaterialParameterInfo(PostProcessMaterial->FocusParameterName), DefaultFocus))
				{
					Error(Prefix + TEXT(": PP focus vector parameter does not exist: ") + PostProcessMaterial->FocusParameterName.ToString());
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
