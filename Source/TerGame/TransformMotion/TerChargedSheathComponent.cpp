#include "TerChargedSheathComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "TransformMotion/TerPresentationActor.h"
#include "TransformMotion/Effect/TerPresentationTransitionEffect_Dissolve.h"

UTerChargedSheathComponent::UTerChargedSheathComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

bool UTerChargedSheathComponent::BeginCharge(UTerWeaponPresentationComponent* InPresentation)
{
	Restore();
	if (!InPresentation || !GetOwner()) return false;
	for (UStaticMeshComponent* Mesh : TInlineComponentArray<UStaticMeshComponent*>(GetOwner()))
	{
		if (Mesh->GetFName() == SheathComponentName) { Sheath = Mesh; break; }
	}
	USceneComponent* Anchor = InPresentation->GetStowedAnchorForActor(Cast<ATerPresentationActor>(GetOwner()));
	if (!Sheath || !Sheath->GetAttachParent() || !Anchor) return false;
	Presentation = InPresentation;
	ReturnAnchor = Anchor;
	OriginalParent = Sheath->GetAttachParent();
	OriginalSocket = Sheath->GetAttachSocketName();
	ClosedRelative = Sheath->GetRelativeTransform();
	ClosedActorRelative = Sheath->GetComponentTransform().GetRelativeTransform(GetOwner()->GetActorTransform());
	for (UMaterialInterface* Material : Sheath->GetMaterials()) OriginalMaterials.Add(Material);
	DissolveParameter = NAME_None;
	FadeInEffect = InPresentation->GetDissolveForActor(Cast<ATerPresentationActor>(GetOwner()));
	FadeOutEffect = InPresentation->GetDissolveForActor(Cast<ATerPresentationActor>(GetOwner()), true);
	// Own independent instances: the sword's presentation dissolve must never fade this sheath.
	for (int32 Index = 0; Index < OriginalMaterials.Num(); ++Index)
	{
		if (OriginalMaterials[Index])
		{
			auto* OriginalMID = Cast<UMaterialInstanceDynamic>(OriginalMaterials[Index]);
			UMaterialInterface* Parent = OriginalMID ? OriginalMID->Parent.Get() : OriginalMaterials[Index].Get();
			auto* Material = UMaterialInstanceDynamic::Create(Parent, this);
			if (OriginalMID) Material->CopyParameterOverrides(OriginalMID);
			Sheath->SetMaterial(Index, Material);
		}
	}
	Phase = EPhase::Charging;
	ConfigureDissolve(FadeInEffect.Get());
	SetVisibility(1);
	bRestoreAfterFall = false;
	Elapsed = 0;
	return true;
}

void UTerChargedSheathComponent::UpdateCharge(float Progress)
{
	if (Phase != EPhase::Charging && Phase != EPhase::Opening && Phase != EPhase::Ready) return;
	OnChargeProgress.Broadcast(FMath::Clamp(Progress, 0.f, 1.f));
	if (Progress >= 1 && Phase == EPhase::Charging)
	{
		// Full charge ejects the sheath immediately; the attack notify is then a no-op.
		Phase = EPhase::Armed;
		OnChargeReady.Broadcast();
		ReleaseSheath();
	}
}

void UTerChargedSheathComponent::ArmRelease()
{
	if (Phase == EPhase::Charging || Phase == EPhase::Opening || Phase == EPhase::Ready)
	{
		Phase = EPhase::Armed;
		SetComponentTickEnabled(false);
	}
}

void UTerChargedSheathComponent::ReleaseSheath()
{
	if (Phase != EPhase::Armed || !Sheath) return;
	FallStart = Sheath->GetComponentTransform();
	// Capture the sheath's blade-aligned frame once: local +Y points towards the tip.
	FallWorldOffset = FallStart.TransformVectorNoScale(FallOffset);
	Sheath->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Elapsed = 0;
	Phase = EPhase::Falling;
	ConfigureDissolve(FadeOutEffect.Get());
	SetVisibility(1);
	SetComponentTickEnabled(true);
	OnSheathReleased.Broadcast();
}

void UTerChargedSheathComponent::CancelCharge()
{
	// A released sheath finishes its path even if the attack was interrupted.
	if (Phase == EPhase::Falling || Phase == EPhase::Returning || Phase == EPhase::Stowed) return;
	Restore();
}

void UTerChargedSheathComponent::OnWeaponStowed()
{
	if (Phase == EPhase::Falling || Phase == EPhase::Returning) bRestoreAfterFall = true;
	else Restore();
}

bool UTerChargedSheathComponent::ControlsMesh(const UMeshComponent* Mesh) const
{
	return Phase != EPhase::Idle && Mesh == Sheath;
}

void UTerChargedSheathComponent::HideGhostSheath(ATerPresentationActor* Ghost) const
{
	if (!Ghost) return;
	for (UStaticMeshComponent* Mesh : TInlineComponentArray<UStaticMeshComponent*>(Ghost))
	{
		if (Mesh->GetFName() == SheathComponentName) Mesh->SetHiddenInGame(Phase != EPhase::Idle);
	}
}

void UTerChargedSheathComponent::SetVisibility(float Visibility)
{
	if (Sheath && !DissolveParameter.IsNone())
		Sheath->SetScalarParameterValueOnMaterials(DissolveParameter, FMath::Lerp(HiddenValue, VisibleValue, Visibility));
}

void UTerChargedSheathComponent::ConfigureDissolve(const UTerPresentationTransitionEffect_Dissolve* Effect)
{
	ActiveDissolve = Effect;
	if (!Effect || !Sheath) return;
	DissolveParameter = Effect->ParameterName;
	VisibleValue = Effect->VisibleValue;
	HiddenValue = Effect->HiddenValue;
	if (Effect->DirectionParameterName.IsNone()) return;
	if (Effect->DirectionParameterType == ETerDissolveDirectionParameterType::Scalar)
		Sheath->SetScalarParameterValueOnMaterials(Effect->DirectionParameterName, Effect->DirectionScalarValue);
	else
	{
		const auto& Direction = Effect->DirectionVectorValue;
		Sheath->SetVectorParameterValueOnMaterials(Effect->DirectionParameterName, FVector(Direction.R, Direction.G, Direction.B));
	}
}

float UTerChargedSheathComponent::GetDissolveProgress(float Duration) const
{
	if (Elapsed >= Duration) return 1.f;
	const auto* Effect = ActiveDissolve.Get();
	if (!Effect) return FMath::Clamp(Elapsed / Duration, 0.f, 1.f);
	// Preserve the transition's delay/duration ratio, fitting it into this choreography phase.
	const float Total = FMath::Max(0.f, Effect->Delay) + FMath::Max(0.f, Effect->Duration);
	const float Time = Elapsed / Duration * Total - FMath::Max(0.f, Effect->Delay);
	if (Time < 0.f) return 0.f;
	const float Alpha = Effect->Duration > 0.f ? FMath::Clamp(Time / Effect->Duration, 0.f, 1.f) : 1.f;
	return Alpha >= 1.f ? 1.f : Effect->Curve ? FMath::Clamp(Effect->Curve->GetFloatValue(Alpha), 0.f, 1.f) : Alpha;
}

void UTerChargedSheathComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!IsValid(Sheath)) { Restore(); return; }
	Elapsed += FMath::Max(0.f, DeltaTime);
	if (Phase == EPhase::Opening)
	{
		const float T = FMath::Clamp(Elapsed / FMath::Max(.01f, OpenDuration), 0.f, 1.f);
		FTransform Open = ClosedRelative;
		Open.AddToTranslation(ClosedRelative.TransformVector(OpenOffset) * FMath::SmoothStep(0.f, 1.f, T));
		Sheath->SetRelativeTransform(Open);
		if (T >= 1) { Phase = EPhase::Ready; SetComponentTickEnabled(false); }
	}
	else if (Phase == EPhase::Falling)
	{
		const float T = FMath::Clamp(Elapsed / FMath::Max(.01f, FallDuration), 0.f, 1.f);
		// Preserve launch velocity along the blade axis until fully dissolved.
		const float Travel = T * (1.2f - 0.2f * T);
		FTransform Pose = FallStart;
		Pose.AddToTranslation(FallWorldOffset * Travel);
		Pose.SetRotation(FallStart.GetRotation() * FQuat::Slerp(FQuat::Identity, FallRotation.Quaternion(), Travel));
		Sheath->SetWorldTransform(Pose);
		SetVisibility(1 - GetDissolveProgress(FMath::Max(.01f, FMath::Min(FallDuration, .5f))));
		if (T >= 1)
		{
			if (!ReturnAnchor.IsValid()) { Restore(); return; }
			Sheath->AttachToComponent(ReturnAnchor.Get(), FAttachmentTransformRules::KeepWorldTransform);
			Sheath->SetRelativeTransform(ClosedActorRelative);
			Phase = EPhase::Returning;
			Elapsed = 0;
			ConfigureDissolve(FadeInEffect.Get());
			SetVisibility(0);
		}
	}
	else if (Phase == EPhase::Returning)
	{
		const float T = FMath::Clamp(Elapsed / FMath::Max(.01f, ReturnFadeDuration), 0.f, 1.f);
		SetVisibility(GetDissolveProgress(FMath::Max(.01f, ReturnFadeDuration)));
		if (T >= 1)
		{
			Phase = EPhase::Stowed;
			SetComponentTickEnabled(false);
			if (bRestoreAfterFall) Restore();
		}
	}
}

void UTerChargedSheathComponent::Restore()
{
	SetComponentTickEnabled(false);
	if (Phase != EPhase::Idle && IsValid(Sheath))
	{
		if (OriginalParent.IsValid())
		{
			Sheath->AttachToComponent(OriginalParent.Get(), FAttachmentTransformRules::KeepRelativeTransform, OriginalSocket);
			Sheath->SetRelativeTransform(ClosedRelative);
		}
		for (int32 Index = 0; Index < OriginalMaterials.Num(); ++Index) Sheath->SetMaterial(Index, OriginalMaterials[Index]);
	}
	OriginalMaterials.Reset();
	ActiveDissolve.Reset();
	FadeOutEffect.Reset();
	FadeInEffect.Reset();
	Phase = EPhase::Idle;
	Sheath = nullptr;
	Presentation.Reset();
	ReturnAnchor.Reset();
	OriginalParent.Reset();
}

void UTerChargedSheathComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Restore();
	Super::EndPlay(Reason);
}
