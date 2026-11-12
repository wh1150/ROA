#include "TransformMotion/TerWeaponTrailComponent.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimNotifyQueue.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "VFX/BulletTime/TerBulletTimeNiagaraComponent.h"

#if WITH_EDITOR
#include "NiagaraDataInterfaceArrayFloat.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
// UE 5.8's array setters reinitialize editor systems; use their proxy update without the editor override step.
#include "../Private/NiagaraDataInterfaceArrayImplHelpers.h"
#endif

const FName UTerWeaponTrailComponent::BladeBaseSamplesParameter(TEXT("User.BladeBaseSamples"));
const FName UTerWeaponTrailComponent::BladeTipSamplesParameter(TEXT("User.BladeTipSamples"));
const FName UTerWeaponTrailComponent::BladeSampleAgesParameter(TEXT("User.BladeSampleAges"));
const FName UTerWeaponTrailComponent::BladeSideSamplesParameter(TEXT("User.BladeSideSamples"));

namespace TerWeaponTrailPrivate
{
	void SetPositionSamples(UNiagaraComponent* Effect, const FName Parameter, const TArray<FVector>& Samples)
	{
#if WITH_EDITOR
		const UWorld* World = Effect->GetWorld();
		if (World && World->WorldType == EWorldType::EditorPreview)
		{
			if (auto* Array = UNiagaraFunctionLibrary::GetDataInterface<UNiagaraDataInterfaceArrayPosition>(Effect, Parameter))
			{
				FNiagaraLWCConverter Converter;
				if (const FNiagaraSystemInstanceControllerPtr Controller = Effect->GetSystemInstanceController())
				{
					if (const FNiagaraSystemInstance* Instance = Controller->GetSystemInstance_Unsafe())
					{
						Converter = Instance->GetLWCConverter();
					}
				}
				TArray<FNiagaraPosition> Positions;
				Positions.SetNumUninitialized(Samples.Num());
				for (int32 Index = 0; Index < Samples.Num(); ++Index)
				{
					Positions[Index] = Converter.ConvertWorldToSimulationPosition(Samples[Index]);
				}
				auto* Proxy = static_cast<UNiagaraDataInterfaceArrayPosition::FProxyType*>(Array->GetProxy());
				Proxy->SetArrayData<FNiagaraPosition>(Positions);
			}
			return;
		}
#endif
		UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayPosition(Effect, Parameter, Samples);
	}

	void SetFloatSamples(UNiagaraComponent* Effect, const FName Parameter, const TArray<float>& Samples)
	{
#if WITH_EDITOR
		const UWorld* World = Effect->GetWorld();
		if (World && World->WorldType == EWorldType::EditorPreview)
		{
			if (auto* Array = UNiagaraFunctionLibrary::GetDataInterface<UNiagaraDataInterfaceArrayFloat>(Effect, Parameter))
			{
				auto* Proxy = static_cast<UNiagaraDataInterfaceArrayFloat::FProxyType*>(Array->GetProxy());
				Proxy->SetArrayData<float>(Samples);
			}
			return;
		}
#endif
		UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayFloat(Effect, Parameter, Samples);
	}

	void SetVectorSamples(UNiagaraComponent* Effect, const FName Parameter, const TArray<FVector>& Samples)
	{
#if WITH_EDITOR
		const UWorld* World = Effect->GetWorld();
		if (World && World->WorldType == EWorldType::EditorPreview)
		{
			if (auto* Array = UNiagaraFunctionLibrary::GetDataInterface<UNiagaraDataInterfaceArrayFloat3>(Effect, Parameter))
			{
				auto* Proxy = static_cast<UNiagaraDataInterfaceArrayFloat3::FProxyType*>(Array->GetProxy());
				Proxy->SetArrayData<FVector>(Samples);
			}
			return;
		}
#endif
		UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector(Effect, Parameter, Samples);
	}

#if ENABLE_DRAW_DEBUG
	TAutoConsoleVariable<int32> CVarDebugSamples(TEXT("ter.WeaponTrail.DebugSamples"), 0,
		TEXT("Draws every blade sample sent to weapon trails: cyan = sub-frame pose samples, yellow = displayed-blade fallback."));
#endif

	/**
	 * Matches by the notify state object the caller passes in. The FAnimNotifyEvent behind EventReference is only
	 * read on Begin; Tick and End use the notify state passed by the caller instead.
	 */
	bool MatchesRequest(const FTerWeaponTrailRequest& Request, const USkeletalMeshComponent* AnimationMesh,
		const UAnimNotifyState* NotifyState, const FAnimNotifyEventReference& EventReference)
	{
		const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
		return NotifyState && Request.AnimationMesh.Get() == AnimationMesh &&
			Request.NotifyState.Get() == NotifyState &&
			Request.NotifyInstanceId == EventReference.GetNotifyInstanceID() &&
			Request.MontageInstanceId == (Context ? Context->MontageInstanceID : INDEX_NONE);
	}
}

UTerWeaponTrailComponent::UTerWeaponTrailComponent()
{
	// Ticks only while sample arrays may hold a previous frame's data; ordered before the sample writers.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	bWantsOnUpdateTransform = true;
}

UNiagaraComponent* UTerWeaponTrailComponent::SpawnTrail(UNiagaraSystem* System, USkeletalMeshComponent* AnimationMesh)
{
	if (!IsValid(AnimationMesh))
	{
		return nullptr;
	}
	// World ownership lets the detached tail finish even if the weapon is removed.
	UNiagaraComponent* Effect = UTerBulletTimeNiagaraComponent::Spawn(
		System, AnimationMesh->GetOwner(), GetComponentTransform());
	if (Effect)
	{
		Effect->SetAbsolute(false, false, true);
		Effect->AttachToComponent(this, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		OrderAgainstSampleWriters(Effect, AnimationMesh);
	}
	return Effect;
}

void UTerWeaponTrailComponent::OrderAgainstSampleWriters(UNiagaraComponent* Effect, USkeletalMeshComponent* AnimationMesh)
{
	// Notify ticks (which write the samples) run inside the mesh tick, or inside the character movement tick when it
	// drives the pose. Per frame: this component clears last frame's arrays -> writers fill them -> the effect spawns.
	TArray<UActorComponent*, TInlineAllocator<2>> Writers;
	Writers.Add(AnimationMesh);
	if (AActor* Owner = AnimationMesh ? AnimationMesh->GetOwner() : nullptr)
	{
		if (UCharacterMovementComponent* Movement = Owner->FindComponentByClass<UCharacterMovementComponent>())
		{
			Writers.Add(Movement);
		}
	}
	for (UActorComponent* Writer : Writers)
	{
		Effect->AddTickPrerequisiteComponent(Writer);
		Writer->AddTickPrerequisiteComponent(this);
	}
}

FTerWeaponTrailRequest* UTerWeaponTrailComponent::FindRequest(const USkeletalMeshComponent* AnimationMesh,
	const UAnimNotifyState* NotifyState, const FAnimNotifyEventReference& EventReference)
{
	return Requests.FindByPredicate([&](const FTerWeaponTrailRequest& Request)
	{
		return TerWeaponTrailPrivate::MatchesRequest(Request, AnimationMesh, NotifyState, EventReference);
	});
}

bool UTerWeaponTrailComponent::HasUserParameter(const UNiagaraComponent* Effect, const FName Name)
{
	const UNiagaraSystem* System = Effect ? Effect->GetAsset() : nullptr;
	if (!System)
	{
		return false;
	}
	TArray<FNiagaraVariable> UserParameters;
	System->GetExposedParameters().GetUserParameters(UserParameters);
	// Stored without the "User." namespace; accept either spelling.
	const FString Short = Name.ToString().Replace(TEXT("User."), TEXT(""));
	return UserParameters.ContainsByPredicate([&](const FNiagaraVariable& Variable)
	{
		const FString VariableName = Variable.GetName().ToString();
		return VariableName == Short || VariableName == Name.ToString();
	});
}

bool UTerWeaponTrailComponent::AcceptsSamples(const UNiagaraComponent* Effect)
{
	return HasUserParameter(Effect, BladeBaseSamplesParameter) && HasUserParameter(Effect, BladeTipSamplesParameter) &&
		HasUserParameter(Effect, BladeSampleAgesParameter);
}

bool UTerWeaponTrailComponent::GetDisplayedBlade(FVector& OutBase, FVector& OutTip) const
{
	USceneComponent* Weapon = GetAttachParent();
	if (!Weapon || !Weapon->DoesSocketExist(BaseSocketName) || !Weapon->DoesSocketExist(TipSocketName))
	{
		return false;
	}
	// Attached weapons may not have updated their world transform when the notify runs.
	Weapon->UpdateComponentToWorld();
	OutBase = Weapon->GetSocketLocation(BaseSocketName);
	OutTip = Weapon->GetSocketLocation(TipSocketName);
	return !OutBase.ContainsNaN() && !OutTip.ContainsNaN();
}

void UTerWeaponTrailComponent::BeginNotifyTrail(USkeletalMeshComponent* AnimationMesh,
	const FAnimNotifyEventReference& EventReference, UNiagaraSystem* OverrideSystem)
{
	const FAnimNotifyEvent* NotifyEvent = EventReference.GetNotify();
	if (!AnimationMesh || !NotifyEvent)
	{
		return;
	}
	const UE::Anim::FAnimNotifyMontageInstanceContext* Context =
		EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	const int32 MontageInstanceId = Context ? Context->MontageInstanceID : INDEX_NONE;
	Requests.RemoveAll([](const FTerWeaponTrailRequest& Request)
	{
		return !Request.Effect.IsValid();
	});
	// Begin runs on the frame the notify fired, so its event is still valid here.
	if (FindRequest(AnimationMesh, NotifyEvent->NotifyStateClass.Get(), EventReference))
	{
		return;
	}
	if (UNiagaraComponent* Effect = SpawnTrail(OverrideSystem ? OverrideSystem : TrailSystem.Get(), AnimationMesh))
	{
		FTerWeaponTrailRequest& Request = Requests.AddDefaulted_GetRef();
		Request.AnimationMesh = AnimationMesh;
		Request.Effect = Effect;
		Request.NotifyState = NotifyEvent->NotifyStateClass.Get();
		Request.NotifyInstanceId = EventReference.GetNotifyInstanceID();
		Request.MontageInstanceId = MontageInstanceId;
		StartSampling(Request, EventReference);
	}
}

void UTerWeaponTrailComponent::StartSampling(FTerWeaponTrailRequest& Request, const FAnimNotifyEventReference& EventReference)
{
	USkeletalMeshComponent* AnimationMesh = Request.AnimationMesh.Get();
	UNiagaraComponent* Effect = Request.Effect.Get();
	FVector DisplayedBase, DisplayedTip;
	if (!AnimationMesh || !Effect || !GetDisplayedBlade(DisplayedBase, DisplayedTip))
	{
		return;
	}
	Request.bAcceptsSamples = AcceptsSamples(Effect);
	Request.bAcceptsSides = HasUserParameter(Effect, BladeSideSamplesParameter);
	const FTransform MeshTransform = AnimationMesh->GetComponentTransform();
	Request.LastMeshTransform = MeshTransform;
	float Now;
	FVector StartBase = DisplayedBase, StartTip = DisplayedTip;
	if (bSubframeSampling &&
		Request.Sampler.Initialize(AnimationMesh, GetAttachParent(), Cast<UAnimSequenceBase>(EventReference.GetSourceObject()),
			EventReference, BaseSocketName, TipSocketName) &&
		Request.Sampler.GetAnimationTime(EventReference, Now))
	{
		// Skip anything before the notify actually fired; the ribbon starts at the sampled pose, like the attack trace.
		Request.Sampler.SampleUntil(Now, true, 1.0f / SampleRate, [&](const FVector& Base, const FVector& Tip, float)
		{
			StartBase = Base;
			StartTip = Tip;
			return true;
		});
	}
	else
	{
		Request.Sampler.Reset();
	}
	// A new ribbon: nothing emitted yet, so the start sample is never skipped.
	Request.FrameEmittedTip = FVector(TNumericLimits<double>::Max());
	BeginSampleFrame(Request);
	Request.FrameEmittedTip = StartTip;
	if (Request.Sampler.IsInitialized())
	{
		// Kept with this frame's samples, so a later update this frame re-places it after the character moves.
		Request.FrameLocalBase.Add(MeshTransform.InverseTransformPosition(StartBase));
		Request.FrameLocalTip.Add(MeshTransform.InverseTransformPosition(StartTip));
		Request.FrameTimes.Add(Request.Sampler.GetLastSampleTime());
	}
	BaseSamples = {StartBase};
	TipSamples = {StartTip};
	SampleAges = {0.0f};
	Request.LastFallbackTip = StartTip;
	if (Request.bAcceptsSamples)
	{
		WriteSamples(Effect, Request.bAcceptsSides);
	}
}

void UTerWeaponTrailComponent::UpdateNotifyTrail(USkeletalMeshComponent* AnimationMesh, const UAnimNotifyState* NotifyState,
	const FAnimNotifyEventReference& EventReference, const float DeltaSeconds)
{
	FTerWeaponTrailRequest* Request = FindRequest(AnimationMesh, NotifyState, EventReference);
	UNiagaraComponent* Effect = Request ? Request->Effect.Get() : nullptr;
	if (!Effect || !AnimationMesh)
	{
		return;
	}
	BaseSamples.Reset();
	TipSamples.Reset();
	SampleAges.Reset();
	const FTransform MeshTransform = AnimationMesh->GetComponentTransform();
	if (Request->SampleFrame != GFrameCounter)
	{
		BeginSampleFrame(*Request);
	}
	float Now;
	bool bPlacedFrameSamples = false;
	if (Request->Sampler.IsInitialized() && Request->Sampler.GetAnimationTime(EventReference, Now))
	{
		// Grid samples only, plus the notify end: sample positions depend on animation time, not on frame rate or play rate.
		// Stored in mesh space; PlaceFrameSamples puts them in the world with the latest mesh transform of this frame.
		const ETerBladeSampleResult Result = Request->Sampler.SampleUntil(Now, Now >= Request->Sampler.GetEndTime(), 1.0f / SampleRate,
			[Request, &MeshTransform](const FVector& Base, const FVector& Tip, const float Time)
			{
				Request->FrameLocalBase.Add(MeshTransform.InverseTransformPosition(Base));
				Request->FrameLocalTip.Add(MeshTransform.InverseTransformPosition(Tip));
				Request->FrameTimes.Add(Time);
				return true;
			});
		if (Result != ETerBladeSampleResult::Completed)
		{
			// Fall back to the displayed blade for the rest of this notify.
			Request->Sampler.Reset();
			Request->FrameLocalBase.Reset();
			Request->FrameLocalTip.Reset();
			Request->FrameTimes.Reset();
		}
		else if (!Request->FrameTimes.IsEmpty())
		{
			// Also rewrites samples an earlier update this frame placed before the character moved.
			PlaceFrameSamples(*Request, MeshTransform, FMath::Min(Now, Request->Sampler.GetEndTime()), DeltaSeconds);
			bPlacedFrameSamples = true;
			if (!TipSamples.IsEmpty())
			{
				Request->LastFallbackTip = TipSamples.Last();
			}
		}
	}
	Request->LastMeshTransform = MeshTransform;
	FVector DisplayedBase, DisplayedTip;
	if (!Request->Sampler.IsInitialized() && GetDisplayedBlade(DisplayedBase, DisplayedTip) &&
		FVector::DistSquared(DisplayedTip, Request->LastFallbackTip) > FMath::Square(0.1f))
	{
		BaseSamples = {DisplayedBase};
		TipSamples = {DisplayedTip};
		SampleAges = {0.0f};
		Request->LastFallbackTip = DisplayedTip;
	}
#if ENABLE_DRAW_DEBUG
	bDebugSamplesFromPose = Request->Sampler.IsInitialized();
#endif
	// No new samples (hit stop, repeated update): the previous frame's arrays are cleared by TickComponent.
	// Re-placed frame samples are written even when spacing left none, replacing an earlier update's arrays.
	if (Request->bAcceptsSamples && (bPlacedFrameSamples || !BaseSamples.IsEmpty()))
	{
		WriteSamples(Effect, Request->bAcceptsSides);
	}
}

void UTerWeaponTrailComponent::BeginSampleFrame(FTerWeaponTrailRequest& Request)
{
	Request.SampleFrame = GFrameCounter;
	Request.FrameStartMeshTransform = Request.LastMeshTransform;
	Request.FrameRangeStart = Request.Sampler.GetLastSampleTime();
	Request.EmittedTip = Request.FrameEmittedTip;
	Request.FrameLocalBase.Reset();
	Request.FrameLocalTip.Reset();
	Request.FrameTimes.Reset();
}

void UTerWeaponTrailComponent::PlaceFrameSamples(FTerWeaponTrailRequest& Request, const FTransform& MeshTransform,
	const float RangeEnd, const float DeltaSeconds)
{
	BaseSamples.Reset();
	TipSamples.Reset();
	SampleAges.Reset();
	const float RangeLength = RangeEnd - Request.FrameRangeStart;
	const double MinSpacingSquared = FMath::Square(FMath::Max(MinSampleSpacing, 0.0f));
	FVector PreviousTip = Request.EmittedTip;
	FTransform Placement;
	for (int32 Index = 0; Index < Request.FrameTimes.Num(); ++Index)
	{
		// Each sample follows the character by its position in this frame's animation range, and ages accordingly.
		const float Alpha = RangeLength > UE_KINDA_SMALL_NUMBER
			? FMath::Clamp((Request.FrameTimes[Index] - Request.FrameRangeStart) / RangeLength, 0.0f, 1.0f) : 1.0f;
		Placement.Blend(Request.FrameStartMeshTransform, MeshTransform, Alpha);
		const FVector Tip = Placement.TransformPosition(Request.FrameLocalTip[Index]);
		// The notify's last sample is always kept, so a large spacing doesn't cut the end of the swing off.
		const bool bNotifyEnd = Request.FrameTimes[Index] >= Request.Sampler.GetEndTime() - UE_KINDA_SMALL_NUMBER;
		if (!bNotifyEnd && FVector::DistSquared(Tip, PreviousTip) < MinSpacingSquared)
		{
			continue;
		}
		BaseSamples.Add(Placement.TransformPosition(Request.FrameLocalBase[Index]));
		TipSamples.Add(Tip);
		SampleAges.Add((1.0f - Alpha) * FMath::Max(DeltaSeconds, 0.0f));
		PreviousTip = Tip;
	}
	Request.FrameEmittedTip = PreviousTip;
}

void UTerWeaponTrailComponent::WriteSamples(UNiagaraComponent* Effect, const bool bWriteSides)
{
	if (!IsValid(Effect) || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (bWriteSides)
	{
		// Each sample carries its own blade direction; one per-frame socket axis would twist sub-frame samples.
		SideSamples.SetNumUninitialized(BaseSamples.Num());
		for (int32 Index = 0; Index < BaseSamples.Num(); ++Index)
		{
			SideSamples[Index] = (TipSamples[Index] - BaseSamples[Index]).GetSafeNormal();
		}
		TerWeaponTrailPrivate::SetVectorSamples(Effect, BladeSideSamplesParameter, SideSamples);
	}
	TerWeaponTrailPrivate::SetPositionSamples(Effect, BladeBaseSamplesParameter, BaseSamples);
	TerWeaponTrailPrivate::SetPositionSamples(Effect, BladeTipSamplesParameter, TipSamples);
	TerWeaponTrailPrivate::SetFloatSamples(Effect, BladeSampleAgesParameter, SampleAges);
	if (!BaseSamples.IsEmpty())
	{
		PendingClear.FindOrAdd(Effect) |= bWriteSides;
		SetComponentTickEnabled(true);
	}
}

void UTerWeaponTrailComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
#if ENABLE_DRAW_DEBUG
	// Drawn once per frame, here rather than in the notify updates: the samples as finally placed last frame (an
	// earlier update may have placed them before the character moved), and the blade as it was rendered.
	if (TerWeaponTrailPrivate::CVarDebugSamples.GetValueOnGameThread() != 0 && GetWorld() && !PendingClear.IsEmpty())
	{
		const FColor Color = bDebugSamplesFromPose ? FColor::Cyan : FColor::Yellow;
		for (int32 Index = 0; Index < BaseSamples.Num(); ++Index)
		{
			DrawDebugLine(GetWorld(), BaseSamples[Index], TipSamples[Index], Color, false, 1.5f, 0, 0.5f);
			DrawDebugPoint(GetWorld(), TipSamples[Index], 6.0f, Color, false, 1.5f);
		}
		FVector RenderedBase, RenderedTip;
		if (GetDisplayedBlade(RenderedBase, RenderedTip))
		{
			DrawDebugLine(GetWorld(), RenderedBase, RenderedTip, FColor::Red, false, 1.5f, 0, 1.0f);
		}
	}
#endif
	// Runs before this frame's writers, after last frame's effects consumed their samples. Frames without a notify
	// update (hit stop, skipped anim ticks) therefore see empty arrays and spawn nothing.
	const TArray<FVector> NoPositions;
	const TArray<float> NoAges;
	for (const auto& Pair : PendingClear)
	{
		if (UNiagaraComponent* Component = Pair.Key.Get())
		{
			TerWeaponTrailPrivate::SetPositionSamples(Component, BladeBaseSamplesParameter, NoPositions);
			TerWeaponTrailPrivate::SetPositionSamples(Component, BladeTipSamplesParameter, NoPositions);
			TerWeaponTrailPrivate::SetFloatSamples(Component, BladeSampleAgesParameter, NoAges);
			if (Pair.Value)
			{
				TerWeaponTrailPrivate::SetVectorSamples(Component, BladeSideSamplesParameter, NoPositions);
			}
		}
	}
	PendingClear.Reset();
	SetComponentTickEnabled(false);
}

void UTerWeaponTrailComponent::EndNotifyTrail(USkeletalMeshComponent* AnimationMesh,
	const UAnimNotifyState* NotifyState, const FAnimNotifyEventReference& EventReference)
{
	if (!NotifyState)
	{
		return;
	}
	TArray<TWeakObjectPtr<UNiagaraComponent>, TInlineAllocator<4>> EffectsToFinish;
	for (int32 Index = Requests.Num() - 1; Index >= 0; --Index)
	{
		if (TerWeaponTrailPrivate::MatchesRequest(Requests[Index], AnimationMesh, NotifyState, EventReference))
		{
			EffectsToFinish.Add(Requests[Index].Effect);
			Requests.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		}
	}
	for (const TWeakObjectPtr<UNiagaraComponent>& Effect : EffectsToFinish)
	{
		FinishTrail(Effect.Get());
	}
}

void UTerWeaponTrailComponent::FinishTrail(UNiagaraComponent* Effect)
{
	if (IsValid(Effect))
	{
		Effect->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		if (IsValid(Effect) && !Effect->IsBeingDestroyed())
		{
			Effect->Deactivate();
		}
	}
}

void UTerWeaponTrailComponent::StopTrails()
{
	const TArray<FTerWeaponTrailRequest> RequestsToStop = MoveTemp(Requests);
	for (const FTerWeaponTrailRequest& Request : RequestsToStop)
	{
		FinishTrail(Request.Effect.Get());
	}
}

void UTerWeaponTrailComponent::RestartTrails()
{
	if (bRestartingTrails || IsBeingDestroyed())
	{
		return;
	}
	TGuardValue<bool> RestartGuard(bRestartingTrails, true);
	TArray<TWeakObjectPtr<UNiagaraComponent>, TInlineAllocator<4>> EffectsToRestart;
	for (const FTerWeaponTrailRequest& Request : Requests)
	{
		EffectsToRestart.Add(Request.Effect);
	}
	for (const TWeakObjectPtr<UNiagaraComponent>& OldEffect : EffectsToRestart)
	{
		FTerWeaponTrailRequest* Request = Requests.FindByPredicate(
			[&OldEffect](const FTerWeaponTrailRequest& Candidate) { return Candidate.Effect == OldEffect; });
		UNiagaraComponent* Effect = OldEffect.Get();
		if (!Request || !IsValid(Effect))
		{
			continue;
		}
		const TWeakObjectPtr<USkeletalMeshComponent> AnimationMesh = Request->AnimationMesh;
		const TWeakObjectPtr<UNiagaraSystem> System = Effect->GetAsset();
		FinishTrail(Effect);
		Request = Requests.FindByPredicate(
			[&OldEffect](const FTerWeaponTrailRequest& Candidate) { return Candidate.Effect == OldEffect; });
		if (!Request || IsBeingDestroyed())
		{
			continue;
		}
		const TWeakObjectPtr<UNiagaraComponent> NewEffect = SpawnTrail(System.Get(), AnimationMesh.Get());
		Request = Requests.FindByPredicate(
			[&OldEffect](const FTerWeaponTrailRequest& Candidate) { return Candidate.Effect == OldEffect; });
		if (!Request || IsBeingDestroyed())
		{
			FinishTrail(NewEffect.Get());
			continue;
		}
		Request->Effect = NewEffect;
		Request->bAcceptsSamples = AcceptsSamples(NewEffect.Get());
		Request->bAcceptsSides = HasUserParameter(NewEffect.Get(), BladeSideSamplesParameter);
		// Samples must not sweep across the jump.
		if (const USkeletalMeshComponent* Mesh = AnimationMesh.Get())
		{
			Request->LastMeshTransform = Mesh->GetComponentTransform();
			BeginSampleFrame(*Request);
		}
	}
}

void UTerWeaponTrailComponent::OnUpdateTransform(EUpdateTransformFlags UpdateTransformFlags, ETeleportType Teleport)
{
	Super::OnUpdateTransform(UpdateTransformFlags, Teleport);
	if (Teleport != ETeleportType::None)
	{
		RestartTrails();
	}
}

void UTerWeaponTrailComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopTrails();
	PendingClear.Reset();
	Super::EndPlay(EndPlayReason);
}

void UTerWeaponTrailComponent::OnUnregister()
{
#if WITH_EDITOR
	if (GetWorld() && GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		const TArray<FTerWeaponTrailRequest> RequestsToDestroy = MoveTemp(Requests);
		for (const FTerWeaponTrailRequest& Request : RequestsToDestroy)
		{
			if (UNiagaraComponent* Effect = Request.Effect.Get())
			{
				Effect->DestroyComponent();
			}
		}
	}
#endif
	Super::OnUnregister();
}
